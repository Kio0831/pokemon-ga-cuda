# Optimización evolutiva de equipos PvP de Pokémon GO con CPU y CUDA

ICC390 · Cómputo Evolutivo

**Integrantes:** Clio Hiromi Parra Alvarado y Johana Guardado.

## Catálogo pequeño de Liga Super

El catálogo produce dos configuraciones de hasta 1,500 PC para cada una de ocho especies: Lanturn, Azumarill, Skarmory, Umbreon, Medicham, Altaria, Whiscash y Trevenant. El espacio contiene 2,688 equipos ordenados de tres especies distintas. Por especie se usa una combinación de IV y nivel de referencia de PvPoke y otra con IV 15/15/15 al mayor medio nivel legal. Las configuraciones se eligieron para verificar el flujo de datos. Por ahora se usan formas estándar, niveles del 1 al 50 y los repertorios de la instantánea, excluyendo los movimientos marcados como exclusivos (eliteMoves).

Desde la raíz del repositorio, con Python 3.10 o posterior:

```powershell
python -B scripts/preprocess_go.py
python -B -m unittest discover -s tests -v
```

Ambos comandos usan la biblioteca estándar de Python y los archivos locales. La instantánea de [PvPoke](https://github.com/pvpoke/pvpoke) está en `data/raw/pvpoke/`. Su manifiesto registra el commit, la fecha de descarga, las URLs y las huellas SHA-256. Se conserva la licencia MIT de PvPoke junto a sus archivos.

Los CSV de `data/processed/` separan especies, movimientos, repertorios y builds. Las especies se identifican con el número de la Pokédex. Los IDs de movimientos se asignan por orden alfabético del identificador en el catálogo completo de la versión fijada. Los IDs son valores de referencia, por lo que la tabla piloto puede tener saltos. En cada build, `level_x2` guarda el doble del nivel para conservar medios niveles con un entero, y `-1` indica un segundo movimiento cargado ausente.

Los scripts originales de PokéAPI y sus CSV en `data/` son el prototipo de datos de los juegos principales. El piloto GO se ejecuta con `scripts/preprocess_go.py`.

## Carga y validación en C++

Desde la raíz, usa una consola con el compilador C++17 y las herramientas de CMake y Ninja disponibles. En Windows puedes usar la consola de desarrollo x64 de Visual Studio.

```powershell
$env:VSLANG = '1033'
cmake -S . -B build/cpu-evaluator -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_EXE_LINKER_FLAGS=/MANIFEST:NO
cmake --build build/cpu-evaluator
ctest --test-dir build/cpu-evaluator --output-on-failure
& .\build\cpu-evaluator\pokemon_ga.exe .\data\processed
```

El ejecutable informa cuántas especies, builds y movimientos válidos cargó. El cargador verifica las referencias entre las tablas y el límite de PC reportado en cada build. El preprocesador calcula los PC a partir de los IV, el nivel y las estadísticas base.

Cada equipo usa un arreglo fijo de tres genes enteros. Las posiciones 0, 1 y 2 corresponden a lead, cambio seguro y cierre. La reparación conserva la primera aparición de cada especie utilizable, reserva esas especies y sustituye los duplicados o IDs desconocidos con especies disponibles. Si la build no pertenece a su especie, asigna la primera build legal por ID. Por último, restaura el rol de cada posición.

## Evaluador de referencia en CPU

El catálogo incluye los multiplicadores por medio nivel y la efectividad de tipos extraída de la misma versión de PvPoke. En la tabla de tipos, un exponente de 1 multiplica el daño por 1.6 y uno de -2 por 0.390625. Para dos tipos defensores se suman los exponentes. El cálculo usa el ataque, defensa y salud efectivos de cada build y el tipo de los movimientos equipados. La fórmula aplica 1.2 si el movimiento coincide con un tipo del atacante y redondea el daño hacia abajo antes de sumar 1.

Los tres rivales fijos se definen por los IDs de build (0, 4, 14), (2, 6, 8) y (10, 12, 5). Cada rival se prueba en el orden listado y con los extremos intercambiados. El candidato mantiene su orden. Cada alineación se combina con tres perfiles de escudos por posición (0, 0, 0), (1, 0, 0) y (1, 1, 0), iguales para ambos lados. Son 18 escenarios.

El evaluador precalcula duelos entre builds. Cada duelo empieza con salud completa y energía cero. El movimiento rápido acumula energía. Cuando hay energía suficiente, se usa el cargado disponible con mayor daño sin escudo. Cada escudo reduce a un punto el daño de un cargado. El daño se aplica al acabar los turnos del movimiento. Los golpes que terminan en el mismo turno se resuelven simultáneamente. Un doble KO o llegar a 480 turnos produce un empate. El escenario reúne un duelo por posición y se gana con más victorias que derrotas. El fitness es (victorias + 0.5 × empates) / escenarios.

Este modelo simplifica el combate real. El cambio seguro representa la segunda posición. No se simulan cambios tácticos, arrastre de salud o energía, prioridad entre cargados ni efectos secundarios de movimientos. Los rivales son casos fijos de prueba. El óptimo del conjunto pequeño puede saturarse y, por sí solo, no distingue la calidad de distintos métodos de búsqueda.

```cmd
cmake --build build/cpu-evaluator
ctest --test-dir build/cpu-evaluator --output-on-failure
build\cpu-evaluator\pokemon_ga.exe --exhaustive data\processed
```

## Comparar las líneas base

```cmd
cmake --build build/cpu-evaluator
ctest --test-dir build/cpu-evaluator --output-on-failure
build\cpu-evaluator\pokemon_ga.exe --baselines 40 42 data\processed
```

El primer número es el presupuesto de evaluaciones por método y el segundo es la semilla. Una evaluación puntúa un equipo completo en los mismos 18 escenarios. Si el método vuelve a proponer un equipo, la evaluación cuenta otra vez. Los tres métodos agotan el mismo presupuesto y conservan el mejor equipo observado. Una puntuación igual conserva el primero que se encontró.

- **Aleatoria.** Muestrea equipos ordenados válidos y sustituye la propuesta completa en cada evaluación.
- **Voraz.** Parte de un equipo válido de la misma secuencia aleatoria inicial. Recorre las tres posiciones y fija, en cada una, la mejor sustitución encontrada con los otros dos genes fijos. Tras una pasada, reinicia desde otro equipo si quedan evaluaciones.
- **Voraz + búsqueda local 1-swap.** Ejecuta la misma pasada voraz. Luego busca la mejor sustitución entre las tres posiciones y repite mientras consiga mejorar. Cada cambio reemplaza una build o la especie con su build en una sola posición. Si se agotan las mejoras y queda presupuesto, reinicia desde otro equipo.

La instancia pequeña sirve para comprobar legalidad, reproducibilidad y control de presupuesto. La comparación experimental se hará con varias semillas.

## Algoritmo genético en CPU

```cmd
cmake --build build/cpu-evaluator
ctest --test-dir build/cpu-evaluator --output-on-failure
build\cpu-evaluator\pokemon_ga.exe --ga 100 42 data\processed --population 20 --generations 5
build\cpu-evaluator\pokemon_ga.exe --baselines 100 42 data\processed
```

El AG usa una población inicial válida, selección por torneo y cruce uniforme por genes completos. Después del cruce se reparan duplicados y roles. Cada gen tiene una probabilidad de mutar y la mutación elige entre cambiar la especie con su build o cambiar la build de la especie actual. Si el tipo de mutación elegido carece de alternativas legales, el gen se conserva.

El reemplazo es generacional. Los individuos élite se copian con su fitness previo y no consumen otra evaluación. La generación 0 corresponde a la población inicial. La ejecución termina al alcanzar el presupuesto de evaluaciones o el límite de generaciones posteriores a la inicial. Si se acaba el presupuesto en mitad de una generación, solo se evalúan los hijos que caben y el historial registra el tamaño real. El historial de la consola incluye generación, población, evaluaciones acumuladas, mejor fitness acumulado y fitness medio de la población.

| Opción | Valor inicial |
|---|---:|
| `--population` | 1,000 |
| `--tournament` | 3 |
| `--crossover` | 0.80 |
| `--mutation` | 0.05 |
| `--elites` | 2 |
| `--generations` | 100 |

El presupuesto y la semilla son argumentos requeridos de `--ga`. Para una comparación a presupuesto idéntico, comprueba el contador final y usa un límite de generaciones suficiente para consumirlo.

## Evaluación en CUDA

El mismo algoritmo genético puede usar el evaluador CPU o CUDA. La CPU sigue generando, cruzando, mutando y reparando los equipos. Antes de la corrida se compactan los resultados de los duelos CPU en una tabla de enteros por build, escenario y posición. Esa tabla se copia a la GPU una vez. En cada lote se copian únicamente los IDs de build de los candidatos. Se usa un bloque por equipo, los hilos procesan escenarios independientes y una reducción dentro del bloque devuelve los conteos de victorias y empates.

La compilación CPU no requiere CUDA. Para la versión GPU, abre una consola de desarrollo x64 con el toolkit de NVIDIA disponible. El ejemplo de arquitectura 75 corresponde a Turing. Selecciona la arquitectura de la GPU en la que harás la demostración.

```cmd
cmake -S . -B build/cuda -G Ninja -DPOKEMON_ENABLE_CUDA=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_CUDA_ARCHITECTURES=75
cmake --build build/cuda
ctest --test-dir build/cuda --output-on-failure
build\cuda\pokemon_ga.exe --ga-cuda 100 42 data\processed --population 20 --generations 5
```

La prueba `cuda_cpu_equivalence` exige igualdad exacta de victorias, empates y derrotas para los 2,688 equipos y verifica que el mejor equipo y su historial coincidan en una corrida genética. Si no hay un dispositivo CUDA, CTest señala esa prueba como omitida. La prueba `batch_table_cpu` comprueba por separado que el formato utilizado por el kernel equivale al evaluador de referencia para todos los equipos.

La salida separa el tiempo de transferencia inicial, las transferencias de población y resultados, el tiempo de kernels, el tiempo acumulado del evaluador y el tiempo total del AG. El historial incluye el tiempo de cada generación. La construcción del evaluador CPU de referencia y su tabla de duelos precede al cronómetro del AG. En CUDA, ese cronómetro sí incluye compactar y transferir la tabla que usará la GPU.

### Equivalencia verificada en Google Colab

La prueba de equipo se ejecutó en Google Colab con una NVIDIA Tesla T4 y NVCC 13.0.88. CTest confirmó la coincidencia exacta de los 2,688 equipos pequeños y del resultado e historial de una corrida genética. El registro está en [`results/cuda_equivalence.txt`](results/cuda_equivalence.txt).

Para medir CPU y GPU de forma apareada en el mismo entorno Colab, ejecuta este comando desde la raíz del proyecto después de compilar y pasar CTest:

```bash
python -B scripts/run_experiments.py --cpu build/colab/pokemon_ga --cuda build/colab/pokemon_ga --data data/processed_large --output /content/resultados_cpu_cuda
```

El mismo ejecutable ofrece ambas versiones. El guion vuelve a exigir la prueba de equivalencia y comprueba que los resultados coincidan en todas las corridas apareadas antes de guardar los CSV.

## Experimentos reproducibles

El guion requiere Python 3.11 o posterior. Para el piloto usa la instancia pequeña, 30 semillas consecutivas (1 a 30), poblaciones de 100, 1,000, 10,000 y 100,000, y exactamente 200,000 evaluaciones de equipo en cada corrida. Las líneas base se ejecutan una vez por semilla porque no usan el tamaño de población. El AG emplea un límite de generaciones suficiente para gastar el mismo presupuesto con elitismo.

La comparación de calidad usa diferencias apareadas por semilla entre el AG y voraz + 1-swap. Se considerará que una configuración supera a la línea base en el piloto si la mediana de esas diferencias es estrictamente positiva. Los empates se cuentan aparte. La tasa de éxito indica la fracción de corridas que alcanzó el óptimo de la enumeración.

```cmd
cmake --build build/cpu-evaluator
.venv\Scripts\python.exe -B scripts\run_experiments.py --cpu build\cpu-evaluator\pokemon_ga.exe --output results\cpu_pilot
```

El guion genera `runs.csv`, `generations.csv`, `summary.csv`, `comparison.csv` y un manifiesto. Para incluir aceleración, ejecuta la comparación CPU–CUDA en la misma máquina NVIDIA y añade `--cuda build\cuda\pokemon_ga.exe` con un directorio de salida diferente. El guion exige que CTest haya ejecutado y aprobado la prueba de equivalencia en esa máquina. Los CSV de solo CPU dejan vacías las columnas de GPU y speedup.

La instancia de ocho especies comprueba el protocolo. Como permite alcanzar fitness 1 con facilidad, para una comparación de calidad más exigente se necesita una instancia mayor y escenarios adicionales fijados antes de medir.

### Resultado del piloto CPU

Las 210 corridas del piloto alcanzaron el óptimo de 1.0. En cada tamaño de población hubo 30 empates del AG con voraz + 1-swap y ninguna mejora estricta. Por el criterio del protocolo, el piloto no respalda la hipótesis de superioridad del AG. El presupuesto y el tamaño pequeño permiten llegar al techo de esta instancia, así que el resultado no se generaliza a una instancia mayor.

Los archivos del piloto se guardan en `results/cpu_pilot/`. `summary.csv` reúne los resultados por método, `comparison.csv` contiene las comparaciones apareadas, y `runs.csv` y `generations.csv` conservan la evidencia de cada corrida. El piloto registra tiempos CPU. Para medir CUDA y la aceleración se necesitan corridas apareadas en el mismo equipo con GPU.

## Instancia grande de la propuesta ICC390

El catálogo grande se genera con la misma instantánea de PvPoke. Incluye 400 especies distintas con ocho builds por especie. El conteo se deriva de las builds por especie y da 32,522,649,600 equipos ordenados sin especies repetidas.

```cmd
.venv\Scripts\python.exe -B scripts\preprocess_go.py --instance large
cmake --build build/cpu-evaluator --clean-first
ctest --test-dir build/cpu-evaluator --output-on-failure
build\cpu-evaluator\pokemon_ga.exe --ga 100 42 data\processed_large --population 20 --generations 5
```

La selección incluye primero a las 24 especies de los rivales fijos y completa el catálogo por número de Pokédex. Usa formas estándar publicadas con referencia de Liga Super en PvPoke, excluye formas especiales y movimientos marcados como exclusivos o retirados, y usa ocho perfiles de IV entre 10 y 15. Para cada perfil escoge el mayor medio nivel entre 20 y 50 que no supere 1,500 PC y varía los movimientos dentro del repertorio regular. Es un subconjunto fijo de Pokémon GO definido por estas reglas.

El archivo `data/processed_large/scenarios.csv` fija ocho equipos rivales, dos órdenes por rival y tres perfiles de escudos, para un total de 48 escenarios. Cada build candidata precalcula duelos solo contra las 24 builds rivales que aparecen en esos escenarios. La instancia pequeña conserva sus 18 escenarios y sirve de referencia exhaustiva.

Para aplicar el mismo protocolo experimental al catálogo grande, pasa `--data data\processed_large --output results\cpu_large` al guion de experimentos. En esa instancia el guion omite la enumeración exhaustiva y deja vacía la tasa de éxito respecto a un óptimo desconocido.

### Resultado CPU de la instancia grande

Con 30 semillas y 200,000 evaluaciones por corrida, voraz y voraz + 1-swap lograron 1.0 en sus 30 corridas. Eso alcanza el máximo posible del fitness para estos 48 escenarios. El AG empató con voraz + 1-swap en 19, 25, 30 y 0 semillas con poblaciones de 100, 1,000, 10,000 y 100,000, respectivamente. En ninguna semilla lo superó. La hipótesis de superioridad del AG queda refutada para esta instancia y este protocolo.

Con 100,000 individuos, la mitad del presupuesto se usa en la población inicial y solo queda para una generación completa de descendientes y dos evaluaciones adicionales. Las diferencias entre tamaños de población se interpretan con ese presupuesto común.

Los 210 registros de corridas, los historiales y sus resúmenes están en `results/cpu_large/`. Esta medición incluye resultados CPU. La equivalencia se verificó por separado en Colab. Los tiempos CUDA y el speedup se obtienen en corridas apareadas.

### Prueba exploratoria con 100 evaluaciones

Se usó la misma instancia grande y los mismos 48 escenarios. Se fijaron 100 evaluaciones por método, una población genética de 20 y 30 semillas nuevas (101 a 130). Este presupuesto se eligió después de la prueba de funcionamiento con la semilla 42.

El fitness mediano fue 0.6250 para el AG, 0.5521 para el azar y 0.4063 para ambos métodos voraces. El AG superó al azar en 20 de 30 semillas, empató en 2 y perdió en 8. Frente a voraz + 1-swap ganó 26 de 30 y perdió 4, con una diferencia mediana apareada de 0.2083.

Este presupuesto permite completar cinco generaciones después de la inicial del AG. En el voraz alcanza para evaluar el equipo inicial y 99 candidatos del primer rol. Por eso su variante con búsqueda local tampoco llega a iniciar la fase de 1-swap. El resultado muestra una ventaja bajo este límite de evaluaciones para las implementaciones probadas. La prueba de 200,000 evaluaciones sigue siendo la comparación con una búsqueda local que sí se ejecuta.

```cmd
.venv\Scripts\python.exe -B scripts\run_experiments.py --cpu build\cpu-evaluator\pokemon_ga.exe --data data\processed_large --output results\cpu_large_budget100 --runs 30 --seed-start 101 --budget 100 --populations 20
```

### Rendimiento CPU–CUDA en Colab con Tesla T4

Se ejecutaron 330 corridas en la instancia de 400 especies, con 200,000 evaluaciones por corrida y 30 semillas por configuración. El ejecutable de Colab fue el mismo para ambas variantes del genético. La comprobación de los CSV confirmó el mismo mejor equipo, victorias, empates, derrotas y trayectoria de fitness en 120 pares de corridas y 67,980 pares de generaciones.

| Población | Mediana del tiempo CPU (ms) | Mediana del tiempo CUDA (ms) | Mediana del speedup por semilla |
|---:|---:|---:|---:|
| 100 | 1,048.05 | 660.20 | 1.59× |
| 1,000 | 1,141.69 | 615.33 | 1.91× |
| 10,000 | 1,790.26 | 703.03 | 2.53× |
| 100,000 | 2,057.05 | 659.88 | 3.10× |

El speedup se calcula por corrida como tiempo total CPU dividido entre tiempo total CUDA, y luego se toma la mediana de esos cocientes. El tiempo total CUDA incluye preparación y transferencia de la tabla, la búsqueda en CPU y la evaluación en GPU. La precomputación común de duelos precede a ambos cronómetros. CUDA fue más rápido en los 120 pares. La población de 100,000 obtuvo la mayor aceleración, con fitness mediano de 0.8958. La población de 10,000 alcanzó fitness mediano de 1.0 con una aceleración mediana de 2.53×.

Los archivos en [`results/colab_t4/`](results/colab_t4/) conservan los contenidos exactos del ZIP exportado por Colab. `runs.csv` incluye tiempos de kernels y transferencias. `generations.csv` incluye el tiempo por generación. El manifiesto registra la configuración y las huellas de los datos y del ejecutable.
