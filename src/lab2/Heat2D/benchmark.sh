
#!/bin/bash
set -e

THREADS=${1:-$(nproc)}

echo "Compiling..."
icx -O2 -xhost -qopenmp heat_original.c -o heat_original -lm
icx -O2 -xhost -qopenmp heat.c -o heat -lm

mkdir -p seq omp

echo "=== Sequential ==="
(cd seq && ../heat_original)

echo ""
echo "=== OpenMP ($THREADS threads) ==="
(cd omp && OMP_NUM_THREADS=$THREADS ../heat)

echo ""
echo "=== Correctness ==="
if cmp -s seq/heat1101.png omp/heat1101.png; then
    echo "PASS: Images are identical"
else
    echo "FAIL: Images differ"
    exit 1
fi

