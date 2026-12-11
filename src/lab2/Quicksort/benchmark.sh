
#!/bin/bash
set -e

THREADS=${1:-$(nproc)}
N=${2:-6000000}

echo "Compiling..."

icpx -O2 -xhost -qopenmp quicksort_original.cpp -o quicksort_original
icpx -O2 -xhost -qopenmp quicksort.cpp -o quicksort

echo ""
echo "=== Sequential ==="
SEQ=$(./quicksort_original "$N")
echo "$SEQ"

echo ""
echo "=== OpenMP ($THREADS threads) ==="
PAR=$(OMP_NUM_THREADS=$THREADS ./quicksort "$N")
echo "$PAR"


SEQ_TIME=$(echo "$SEQ" | grep "quicksort took" | awk '{print $3}')
PAR_TIME=$(echo "$PAR" | grep "quicksort took" | awk '{print $3}')

echo ""
echo "=== Performance ==="
echo "Sequential: $SEQ_TIME seconds"
echo "OpenMP:     $PAR_TIME seconds"

awk -v s="$SEQ_TIME" -v p="$PAR_TIME" \
    'BEGIN { printf "Speedup: %.2fx\n", s/p }'

