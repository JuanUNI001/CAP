
#!/bin/bash
set -e

THREADS=${1:-$(nproc)}

echo "Compiling..."

icx -O2 -std=c99 -qopenmp -Wno-unused-parameter \
    headless.c timing.c solver_original.c -o headless_original

icx -O2 -std=c99 -qopenmp -Wno-unused-parameter \
    headless.c timing.c solver.c -o headless

echo ""
echo "=== Sequential ==="
./headless_original | tee sequential.txt

echo ""
echo "=== OpenMP ($THREADS threads) ==="
OMP_NUM_THREADS=$THREADS ./headless | tee parallel.txt

echo ""
echo "=== Performance ==="

SEQ=$(grep "Iterations time" sequential.txt | awk '{print $3}')
PAR=$(grep "Iterations time" parallel.txt | awk '{print $3}')

echo "Sequential: $SEQ seconds"
echo "OpenMP:     $PAR seconds"

awk -v s="$SEQ" -v p="$PAR" \
    'BEGIN { printf "Speedup: %.2fx\n", s/p }'

