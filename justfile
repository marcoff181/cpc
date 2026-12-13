init:
    cmake -B build

# loads correct python version needed for cluster
cluster-python:
    module load Python/3.12.3-GCCcore-13.3.0

build:
    cmake --build build --parallel

run:
    # ./build/spmv

clean:
    rm -rf build

ts := `date +%Y-%m-%d_%H-%M-%S`

exp-gen exp:
    python3 experiments/gen.py experiments/{{exp}}.toml results/{{exp}}_{{ts}}

exp-run exp: (exp-gen exp)
    cd results/{{exp}}_{{ts}} && for f in *.sh; do qsub "$f"; done

# opens a watch command that monitors job submission status
qstat:
    watch -n 0.1 qstat -wu $USER
