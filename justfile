# ============= LOCAL OPERATIONS =====================
# these commands can be used on any machine (that has the required dependencies) to build and run the project and experiments

[group('local')]
# initializes cmake project with build directory "./build"
init:
    cmake -B build

[group('local')]
# builds the project, using cmake parallel option for (maybe)faster compile times
build:
    cmake --build build --parallel

# run:
# ./build/spmv

[group('local')]
# remove build directory
clean:
    rm -rf build

ts := `date +%Y-%m-%d_%H-%M-%S`

[group('local')]
# generates the pbs bash scripts, depends on the build recipe to avoid needing to run `just build` before this recipe
exp-gen exp: build
    python3 experiments/gen.py experiments/{{exp}}.toml results/{{exp}}_{{ts}}


# ============= CLUSTER COMMANDS =====================
# these commands extend the previous commands to add support for execution on a PBS-managed hpc cluster, they will not work if run on your local machine

[group('cluster')]
# must be run once per cluster login, purges modules to avoid loading errors, adds needed modules, then calls the standard init recipe
cls-init: && init
    module purge
    module load OpenMPI/4.1.5-GCC-12.3.0
    module load Python/3.12.3-GCCcore-13.3.0

[group('cluster')]
# opens a watch command that monitors job submission status
qstat:
    watch -n 0.1 qstat -wu $USER

[group('cluster')]
exp-run exp: (exp-gen exp) 
    cd results/{{exp}}_{{ts}} && for f in *.sh; do qsub "$f"; done
