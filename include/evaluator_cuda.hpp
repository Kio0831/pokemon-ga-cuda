#pragma once

#include "batch_fitness.hpp"

#include <memory>
#include <string>

namespace pogo {

struct CudaTiming {
    double static_h2d_ms = 0.0;
    double population_h2d_ms = 0.0;
    double kernel_ms = 0.0;
    double results_d2h_ms = 0.0;
    double batch_total_ms = 0.0;
    std::size_t batches = 0;
};

class CudaEvaluator {
public:
    static bool available(std::string& reason);
    explicit CudaEvaluator(const BatchFitnessTable& table);
    ~CudaEvaluator();

    std::vector<Fitness> evaluate(const std::vector<Team>& teams);
    CudaTiming timing() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pogo
