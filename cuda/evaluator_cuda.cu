#include <cuda_runtime.h>

#include "evaluator_cuda.hpp"

#include <chrono>
#include <stdexcept>

namespace pogo {
namespace {

constexpr int block_size = 128;
using Clock = std::chrono::steady_clock;

double milliseconds(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void check(cudaError_t error, const char* operation) {
    if (error != cudaSuccess) {
        throw std::runtime_error(std::string(operation) + ": " + cudaGetErrorString(error));
    }
}

template <class T>
class DeviceBuffer {
public:
    DeviceBuffer() = default;
    DeviceBuffer(const DeviceBuffer&) = delete;
    DeviceBuffer& operator=(const DeviceBuffer&) = delete;
    ~DeviceBuffer() { if (data_) cudaFree(data_); }

    void reserve(std::size_t count) {
        if (count <= capacity_) {
            return;
        }
        if (data_) {
            check(cudaFree(data_), "cudaFree");
            data_ = nullptr;
            capacity_ = 0;
        }
        check(cudaMalloc(reinterpret_cast<void**>(&data_), count * sizeof(T)), "cudaMalloc");
        capacity_ = count;
    }

    T* get() const { return data_; }

private:
    T* data_ = nullptr;
    std::size_t capacity_ = 0;
};

class Event {
public:
    Event() { check(cudaEventCreate(&handle), "cudaEventCreate"); }
    Event(const Event&) = delete;
    Event& operator=(const Event&) = delete;
    ~Event() { cudaEventDestroy(handle); }
    cudaEvent_t handle{};
};

__global__ void evaluate_teams(const std::int8_t* table, const int* teams, int scenario_count,
                               BattleCounts* results) {
    const auto* team = teams + static_cast<std::size_t>(blockIdx.x) * 3;
    const int lane = threadIdx.x;
    int wins = 0;
    int ties = 0;
    for (int scenario = lane; scenario < scenario_count; scenario += block_size) {
        const int balance = scenario_balance(table, team, scenario, scenario_count);
        wins += balance > 0;
        ties += balance == 0;
    }

    __shared__ BattleCounts partial[block_size];
    partial[lane] = {wins, ties};
    __syncthreads();
    for (int stride = block_size / 2; stride > 0; stride /= 2) {
        if (lane < stride) {
            partial[lane].wins += partial[lane + stride].wins;
            partial[lane].ties += partial[lane + stride].ties;
        }
        __syncthreads();
    }
    if (lane == 0) {
        results[blockIdx.x] = partial[0];
    }
}

} // namespace

struct CudaEvaluator::Impl {
    explicit Impl(const BatchFitnessTable& source) : table(source) {
        int device = 0;
        cudaDeviceProp properties{};
        check(cudaGetDevice(&device), "cudaGetDevice");
        check(cudaGetDeviceProperties(&properties, device), "cudaGetDeviceProperties");
        max_blocks = properties.maxGridSize[0];
        static_scores.reserve(table.scores().size());
        const auto start = Clock::now();
        check(cudaMemcpy(static_scores.get(), table.scores().data(), table.scores().size() * sizeof(std::int8_t),
                         cudaMemcpyHostToDevice), "Transferencia de tabla");
        times.static_h2d_ms = milliseconds(start);
    }

    const BatchFitnessTable& table;
    DeviceBuffer<std::int8_t> static_scores;
    DeviceBuffer<int> population;
    DeviceBuffer<BattleCounts> results;
    Event start_kernel;
    Event end_kernel;
    int max_blocks = 0;
    CudaTiming times;
};

bool CudaEvaluator::available(std::string& reason) {
    int devices = 0;
    const auto error = cudaGetDeviceCount(&devices);
    if (error != cudaSuccess || devices == 0) {
        reason = error != cudaSuccess ? cudaGetErrorString(error) : "No se encontro una GPU NVIDIA";
        return false;
    }
    reason.clear();
    return true;
}

CudaEvaluator::CudaEvaluator(const BatchFitnessTable& table) : impl_(std::make_unique<Impl>(table)) {}
CudaEvaluator::~CudaEvaluator() = default;

std::vector<Fitness> CudaEvaluator::evaluate(const std::vector<Team>& teams) {
    if (teams.empty()) {
        return {};
    }
    auto& state = *impl_;
    if (teams.size() > static_cast<std::size_t>(state.max_blocks)) {
        throw std::invalid_argument("El lote excede el numero de bloques admitido por la GPU");
    }
    const auto total_start = Clock::now();
    const auto encoded = state.table.encode(teams);
    state.population.reserve(encoded.size());
    state.results.reserve(teams.size());
    std::vector<BattleCounts> counts(teams.size());

    auto start = Clock::now();
    check(cudaMemcpy(state.population.get(), encoded.data(), encoded.size() * sizeof(int),
                     cudaMemcpyHostToDevice), "Transferencia de poblacion");
    state.times.population_h2d_ms += milliseconds(start);

    const int scenarios = state.table.scenario_count();
    check(cudaEventRecord(state.start_kernel.handle), "Evento de inicio de kernel");
    evaluate_teams<<<static_cast<unsigned>(teams.size()), block_size>>>(
        state.static_scores.get(), state.population.get(), scenarios, state.results.get());
    check(cudaGetLastError(), "Lanzamiento de evaluate_teams");
    check(cudaEventRecord(state.end_kernel.handle), "Evento de fin de kernel");
    check(cudaEventSynchronize(state.end_kernel.handle), "Ejecucion de evaluate_teams");
    float kernel_time = 0.0f;
    check(cudaEventElapsedTime(&kernel_time, state.start_kernel.handle, state.end_kernel.handle), "Tiempo de kernel");
    state.times.kernel_ms += kernel_time;

    start = Clock::now();
    check(cudaMemcpy(counts.data(), state.results.get(), counts.size() * sizeof(BattleCounts),
                     cudaMemcpyDeviceToHost), "Transferencia de resultados");
    state.times.results_d2h_ms += milliseconds(start);

    std::vector<Fitness> scores;
    scores.reserve(counts.size());
    for (const auto& count : counts) {
        scores.push_back({count.wins, count.ties, scenarios - count.wins - count.ties});
    }
    ++state.times.batches;
    state.times.batch_total_ms += milliseconds(total_start);
    return scores;
}

CudaTiming CudaEvaluator::timing() const { return impl_->times; }

} // namespace pogo
