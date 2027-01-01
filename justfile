#NOTE: the just command runner by default spawns a new process for each line of the recipe,
# so doing stuff like module load affects neither the shell from which just was run, neither the following lines. 


ts := `date +%Y-%m-%d_%H-%M-%S`
root := justfile_directory()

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

run algo: build
    @OMP_NUM_THREADS=4 mpirun --bind-to none --report-bindings -n 4 ./build/algorithms/{{algo}}/{{algo}} 100000000 1000000 18 2 10

# remove build directory
[group('local')]
clean:
    rm -rf build


# generates the pbs bash scripts, depends on the build recipe to avoid needing to run `just build` before this recipe
[group('local')]
exp-gen exp: build
    python3 experiments/gen.py experiments/{{exp}}.toml results/{{exp}}_{{ts}}


# ============= CLUSTER COMMANDS =====================
# these commands extend the previous commands to add support for execution on a PBS-managed hpc cluster, they will not work if run on your local machine

# as of now it just call the standard init recipe
[group('cluster')]
cls-init: && init

# opens a watch command that monitors job submission status
[group('cluster')]
cls-qstat:
    watch -n 1 qstat -wu $USER

# qdels all jobs submitted by calling user
[group('cluster')]
cls-qclear:
    qselect -u $USER | xargs qdel

# loads needed modules, then calls exp-gen
[group('cluster')]
cls-exp-gen exp: # the shebang makes the entire recipe run in the same shell, allowing exp-gen to use the loaded Python
    #!/usr/bin/env bash  
    module purge # avoid module conflicts 
    module load Python/3.12.3-GCCcore-13.3.0
    just --set ts "{{ts}}" exp-gen {{exp}} # passes the ts variable as it would be recalculated otherwise

# loads needed modules, calls exp-gen, runs the pbs scripts in the folder, then calls qstat recipe
[group('cluster')]
cls-exp-run exp: && cls-qstat
    #!/usr/bin/env bash
    just --set ts "{{ts}}" cls-exp-gen {{exp}}  # passes the ts variable as it would be recalculated otherwise
    cd results/{{exp}}_{{ts}} && for f in *.sh; do qsub -v ROOT={{root}} "$f"; done # passes the root so that the pbs scripts can find the build directory 

# merges the results for each experiment into a single tsv
[group('cluster')]
cls-merge:
    #!/usr/bin/env bash  
    module purge # avoid module conflicts 
    module load Python/3.12.3-GCCcore-13.3.0
    python3 experiments/merge.py 
