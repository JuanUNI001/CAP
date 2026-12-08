#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <omp.h>
#include <mpi.h> 

#include "colormap.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

// Simulation parameters
static const unsigned int N = 500;

static const float SOURCE_TEMP = 5000.0f;
static const float BOUNDARY_TEMP = 1000.0f;

static const float MIN_DELTA = 0.05f;
static const unsigned int MAX_ITERATIONS = 20000;


static unsigned int idx(unsigned int x, unsigned int y, unsigned int stride) {
    return y * stride + x;
}

static void init(unsigned int source_x, unsigned int source_y, float * matrix) {
	// init
	memset(matrix, 0, N * N * sizeof(float));

	// place source
	matrix[idx(source_x, source_y, N)] = SOURCE_TEMP;

	// fill borders
	for (unsigned int x = 0; x < N; ++x) {
		matrix[idx(x, 0,   N)] = BOUNDARY_TEMP;
		matrix[idx(x, N-1, N)] = BOUNDARY_TEMP;
	}
	for (unsigned int y = 0; y < N; ++y) {
		matrix[idx(0,   y, N)] = BOUNDARY_TEMP;
		matrix[idx(N-1, y, N)] = BOUNDARY_TEMP;
	}
}

static void init_local(unsigned int source_x, unsigned int source_y, float * matrix, 
		       int local_rows, int y_start, int rank, int size) {
	
	memset(matrix, 0, (local_rows + 2) * N * sizeof(float));
	
	// initialize local rows
	for (int y = 1; y <= local_rows; ++y) {
		const int global_y = y_start + y - 1;
		
		matrix[idx(0, y, N)] = BOUNDARY_TEMP;
		matrix[idx(N-1, y, N)] = BOUNDARY_TEMP;
		
		// place source
		if (global_y == (int)source_y) {
			matrix[idx(source_x, y, N)] = SOURCE_TEMP;
		}
	}

	// initialize ghost rows
	if (rank == 0) {
    		for (int x = 0; x < N; ++x)
        		matrix[idx(x, 0, N)] = BOUNDARY_TEMP;
	}

	if (rank == size - 1) {
    		for (int x = 0; x < N; ++x)
        		matrix[idx(x, local_rows + 1, N)] = BOUNDARY_TEMP;
	}
}


static void step(unsigned int source_x, unsigned int source_y, const float * current, float * next                ,int local_rows, int y_start) {

	for (unsigned int y = 1; y <= local_rows; ++y) {
		const int global_y = y_start + y - 1;

		for (unsigned int x = 1; x < N-1; ++x) {
			if (global_y == (int)source_y && x == (int)source_x)
				continue;

			next[idx(x, y, N)] = (current[idx(x, y-1, N)] +
			current[idx(x-1, y, N)] +
			current[idx(x+1, y, N)] +
			current[idx(x, y+1, N)]) / 4.0f;
		}
	}
}


static float diff(const float * current, const float * next, int local_rows) {
	float maxdiff = 0.0f;
	for (unsigned int y = 1; y <= local_rows; ++y) {
		for (unsigned int x = 1; x < N-1; ++x) {
			maxdiff = fmaxf(maxdiff, fabsf(next[idx(x, y, N)] - current[idx(x, y, N)]));
		}
	}

	float global_maxdiff = 0.0f;
	MPI_Allreduce(&maxdiff, &global_maxdiff, 1, MPI_FLOAT, MPI_MAX, MPI_COMM_WORLD);

	return global_maxdiff;
}


void write_png(float * current, int iter) {
	char file[100];
	uint8_t * image = malloc(3 * N * N * sizeof(uint8_t));
	float maxval = fmaxf(SOURCE_TEMP, BOUNDARY_TEMP);

	for (unsigned int y = 0; y < N; ++y) {
		for (unsigned int x = 0; x < N; ++x) {
			unsigned int i = idx(x, y, N);
			colormap_rgb(COLORMAP_MAGMA, current[i], 0.0f, maxval, &image[3*i], &image[3*i + 1], &image[3*i + 2]);
		}
	}
	sprintf(file,"heat%i.png", iter);
	stbi_write_png(file, N, N, 3, image, 3 * N);

	free(image);
}


int main(int argc, char **argv) {
	MPI_Init(&argc, &argv);
	int rank, size;
    	MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    	MPI_Comm_size(MPI_COMM_WORLD, &size);

	if (size > N-2) {
        	if (rank == 0)
        	    printf("Too many processes!\n");
        	MPI_Finalize();
        	return 1;
    	}

	const int base = (N-2) / size;
	const int remainder = (N-2) % size;
	const int local_rows = base + (rank < remainder);
	const int y_start = 1 + rank * base + (rank < remainder ? rank : remainder);

	// Allocate local matrices and ghost rows
	const size_t array_size = (local_rows + 2) * N * sizeof(float);
	float *current = malloc(array_size);
	float *next = malloc(array_size);

	// Generate source coordinates
	unsigned int source_x = 0, source_y = 0;

	if (rank == 0){
		srand(0);
		source_x = rand() % (N-2) + 1;
		source_y = rand() % (N-2) + 1;
		printf("Heat source at (%u, %u)\n", source_x, source_y);
	}

	MPI_Bcast(&source_x, 1, MPI_UNSIGNED, 0, MPI_COMM_WORLD);
	MPI_Bcast(&source_y, 1, MPI_UNSIGNED, 0, MPI_COMM_WORLD);

	init_local(source_x, source_y, current, local_rows, y_start, rank, size);
	memcpy(next, current, array_size);

	const int up = (rank == 0) ? MPI_PROC_NULL : rank - 1;
	const int down = (rank == size-1) ? MPI_PROC_NULL : rank + 1;

	MPI_Barrier(MPI_COMM_WORLD);
	const double start = omp_get_wtime();
	unsigned int it = 0;
	float t_diff = SOURCE_TEMP;

	for (it = 0; (it < MAX_ITERATIONS) && (t_diff > MIN_DELTA); ++it) {

        	MPI_Sendrecv(&current[idx(0, 1, N)], N, MPI_FLOAT,
                     up, 0,
                     &current[idx(0, local_rows+1, N)], N, MPI_FLOAT,
                     down, 0,
                     MPI_COMM_WORLD, MPI_STATUS_IGNORE);

        	MPI_Sendrecv(&current[idx(0, local_rows, N)], N, MPI_FLOAT,
                     down, 1,
                     &current[idx(0, 0, N)], N, MPI_FLOAT,
                     up, 1,
                     MPI_COMM_WORLD, MPI_STATUS_IGNORE);


		step(source_x, source_y, current, next, local_rows, y_start);
		t_diff = diff(current, next, local_rows);
		if(rank == 0 && it%(MAX_ITERATIONS/10)==0){
			printf("%u: %f\n", it, t_diff);
		}

		float * swap = current;
		current = next;
		next = swap;
	}
	MPI_Barrier(MPI_COMM_WORLD);
	const double stop = omp_get_wtime();
	
	if (rank == 0)
		printf("Computing time %f s.\n", stop - start);

	// Gather all interior rows
	int *recvcounts = malloc(size * sizeof(int));
	int *displs = malloc(size * sizeof(int));

	for (int p = 0; p < size; ++p) {
		const int rows = base + (p < remainder);
		const int first = 1 + p * base + (p < remainder ? p : remainder);
		recvcounts[p] = rows * N;
		displs[p] = first * N;
	}

	float *global = NULL;

	if (rank == 0) {
		global = malloc(N * N * sizeof(float));
		init(source_x, source_y, global);
	}

	MPI_Gatherv(&current[N], local_rows * N, MPI_FLOAT,global, recvcounts, 
	            displs, MPI_FLOAT, 0, MPI_COMM_WORLD);

	if (rank == 0)
		write_png(global, it);

	free(global);
	free(recvcounts);
	free(displs);
	free(current);
	free(next);

	MPI_Finalize();
	return 0;
}
