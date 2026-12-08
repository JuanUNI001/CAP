
#!/bin/bash

set -e

# Configuration
PROCESSES=4

# Help
usage() {
    echo "Usage: $0 [OPTIONS] [PROCESSES]"
    echo ""
    echo "Options:"
    echo "  -h, --help     Show this help"
    echo "  -c, --clean    Remove generated files"
    echo ""
    echo "Arguments:"
    echo "  PROCESSES      Number of MPI processes (default: 4)"
    echo ""
    echo "Examples:"
    echo "  $0             Run with 4 processes"
    echo "  $0 8           Run with 8 processes"
    echo "  $0 --clean     Clean generated files"
}

# Clean
clean() {
    echo "Cleaning generated files..."
    rm -f heat_original heat_mpi \
        heat_sequential.png heat_mpi.png \
        heat*.png seq_time.txt \
        sequential.log mpi.log
    echo "Clean complete."
}

# Parse arguments
for arg in "$@"; do
    case "$arg" in
        -h|--help)
            usage
            exit 0
            ;;
        -c|--clean)
            clean
            exit 0
            ;;
        *)
            if [[ "$arg" =~ ^[1-9][0-9]*$ ]]; then
                PROCESSES=$arg
            else
                echo "Invalid argument: $arg"
                usage
                exit 1
            fi
            ;;
    esac
done

echo "=================================="
echo " Heat simulation benchmark"
echo " MPI processes: $PROCESSES"
echo "=================================="

# Compile both versions
echo "[1/4] Compiling..."

gcc -O3 heat_original.c -lm -fopenmp -o heat_original
mpicc -O3 heat.c -lm -fopenmp -o heat_mpi

# Run sequential version
echo "[2/4] Running sequential version..."

rm -f heat*.png

./heat_original > sequential.log

mv heat20000.png heat_sequential.png

# Run MPI version
echo "[3/4] Running MPI version ($PROCESSES processes)..."

mpirun -np "$PROCESSES" ./heat_mpi > mpi.log

MPI_IMAGE=$(find . -maxdepth 1 -name 'heat*.png' \
    ! -name 'heat_sequential.png' | head -n 1)

if [ -z "$MPI_IMAGE" ]; then
    echo "ERROR: MPI image not found"
    exit 1
fi

mv "$MPI_IMAGE" heat_mpi.png

# Compare images
echo "[4/4] Comparing results..."

if cmp -s heat_sequential.png heat_mpi.png; then
    echo "Images are IDENTICAL"
else
    echo "Images are DIFFERENT"
    if command -v magick >/dev/null 2>&1; then
        magick compare -metric AE \
            heat_sequential.png heat_mpi.png null: 2>&1 || true
    fi
fi

# Extract execution times
SEQ_TIME=$(grep "Computing time" sequential.log | awk '{print $3}')
MPI_TIME=$(grep "Computing time" mpi.log | awk '{print $3}')

echo ""
echo "========== RESULTS =========="
echo "Sequential: ${SEQ_TIME} seconds"
echo "MPI ($PROCESSES processes): ${MPI_TIME} seconds"

if [ -n "$SEQ_TIME" ] && [ -n "$MPI_TIME" ]; then
    awk -v s="$SEQ_TIME" -v p="$MPI_TIME" \
        'BEGIN {
            if (p > 0)
                printf "Speedup: %.2fx\n", s/p
        }'
fi

echo "============================="

