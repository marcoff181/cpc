# ============= LOCAL OPERATIONS =====================
# these commands can be used on any machine (that has the required dependencies) to build and run the project and experiments

# initializes cmake project with build directory "./build"
[group('local')]
init:
    cmake -B build

# builds the project, using cmake parallel option for (maybe)faster compile times
[group('local')]
build:
    cmake --build build --parallel

# run:
# ./build/spmv

# remove build directory
[group('local')]
clean:
    rm -rf build

ts := `date +%Y-%m-%d_%H-%M-%S`

# generates the pbs bash scripts, depends on the build recipe to avoid needing to run `just build` before this recipe
[group('local')]
exp-gen exp: build
    python3 experiments/gen.py experiments/{{exp}}.toml results/{{exp}}_{{ts}}


# ============= CLUSTER COMMANDS =====================
# these commands extend the previous commands to add support for execution on a PBS-managed hpc cluster, they will not work if run on your local machine

# must be run once per cluster login, purges modules to avoid loading errors, adds needed modules, then calls the standard init recipe
[group('cluster')]
cls-init: && init
    module purge
    module load OpenMPI/5.0.3-GCC-13.3.0  
    module load Python/3.12.3-GCCcore-13.3.0

# opens a watch command that monitors job submission status
[group('cluster')]
qstat:
    watch -n 0.1 qstat -wu $USER

[group('cluster')]
exp-run exp: (exp-gen exp) 
    cd results/{{exp}}_{{ts}} && for f in *.sh; do qsub "$f"; done
