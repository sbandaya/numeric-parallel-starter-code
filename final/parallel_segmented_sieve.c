#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <mpi.h>
#include <omp.h>

//counts all primes from 0 - 2^32 Billion and factors any semi-prime <= 2^64
#define MAX (4294967296ULL)

//number of omp threads per mpi process
#define NUM_THREADS 2

// Set your CPU's L1 data cache size (in bytes) here
const int64_t L1D_CACHE_SIZE = 32768;

//stores data from segmented sieve function for output in main
typedef struct
{
    long long count; //number of primes in range
    unsigned long long largest; //largest prime in range
    unsigned long long p1, p2;// prime factors of large semiprime
    int found;//marks if factors were found
} sieve_data;

//exmaple code in c++ https://github.com/kimwalisch/primesieve/wiki/Segmented-sieve-of-Eratosthenes
//limit is the upper bound of the sieve = MAX
//SP is the semiprime to be factored at most a 64 bit integer
//start and end are the block of [0..limit] this thread sieves
//no longer uses bitmap required in basic implementation lowering memory requirements
sieve_data segmented_sieve(int64_t limit, unsigned long long SP, int64_t start, int64_t end)
{
    // intialize sieve_data
    sieve_data sd = {0,0,0,0,0};

    //only primes up to sqrt(limit) needed for cross off
    int64_t sqrt_limit = (int64_t) sqrt((double) limit);

    //intialize segment size which must not be lower than the sqrt(limit)
    int64_t segment_size = (sqrt_limit > L1D_CACHE_SIZE) ? sqrt_limit : L1D_CACHE_SIZE;

    //account for 2 since sieve only looks at odd numbers (only the block containing 2)
    int64_t count = (start > 2 || end < 2) ? 0 : 1;

    // we sieve primes >= 3
    int64_t i = 3;
    int64_t n = (start < 3) ? 3 : (start | 1); //first odd number in this block
    int64_t s = 3;

    //allocate memory for numbers/primes/multiples needed for the segment
    char *sieve = malloc((size_t) segment_size);
    char *is_prime = malloc((size_t) (sqrt_limit + 1));
    int64_t *primes = malloc((size_t) (sqrt_limit + 1) * sizeof(int64_t));
    int64_t *multiples = malloc((size_t) (sqrt_limit + 1) * sizeof(int64_t));
    size_t nprimes = 0;

    if (!sieve || !is_prime || !primes || !multiples)
    {
        perror("malloc");
        exit(-1);
    }

    //mark all numbers up to sqrt(limit) as prime
    memset(is_prime, 1, (size_t) (sqrt_limit + 1));

    //check for 2 (only the block containing 2)
    if (start <= 2 && end >= 2)
    {
        sd.largest = 2;
        if (SP % 2 == 0)
        {
            sd.p1 = 2;
            sd.p2 = SP / 2;
            sd.found = 1;
        }
  }

    //marks off non primes per segment
    for (int64_t low = start; low <= end; low += segment_size)
    {
        //mark all numbers in current segment as prime
        memset(sieve, 1, (size_t) segment_size);

        // current segment = [low, high]
        int64_t high = low + segment_size - 1;
        high = (high < end) ? high : end;

        // generate sieving primes using simple sieve of Eratosthenes
        for (; i * i <= high; i += 2)
        {
            if (is_prime[i])
            {
                for (int64_t j = i * i; j <= sqrt_limit; j += i)
                {
                    is_prime[j] = 0;
                }
            }
        }

        // initialize sieving primes for segmented sieve
        for (; s * s <= high; s += 2)
        {
            if (is_prime[s])
            {
                //first odd multiple of s in this segment, at least s*s
                //(same as s * s - low in the sequential version when the block starts at 0)
                int64_t first = (s * s >= low) ? s * s : ((low + s - 1) / s) * s;
                if ((first & 1) == 0)
                    first += s;
                primes[nprimes] = s;
                multiples[nprimes] = first - low;
                nprimes++;
            }
        }

        // sieve the current segment
        for (size_t k = 0; k < nprimes; k++)
        {
            int64_t j = multiples[k];
            for (int64_t step = primes[k] * 2; j < segment_size; j += step)
            {
                sieve[j] = 0;
            }
            multiples[k] = j - segment_size;
        }


        for (; n <= high; n += 2)
        {
            if (sieve[n - low]) // n is a prime
            {
                //check for prime factors and update sieve_data
                count++;
                sd.largest = (unsigned long long) n;
                if(!sd.found && SP % (unsigned long long) n == 0)
                {
                    sd.p1 = (unsigned long long) n;
                    sd.p2 = SP / (unsigned long long) n;
                    sd.found = 1;
                }
            }
        }
    }
    sd.count = count;

    free(sieve);
    free(is_prime);
    free(primes);
    free(multiples);
    return sd;
}

int main(int argc, char *argv[])
{
    unsigned long long SP; // semiprime
    char *endptr;
    sieve_data sd;
    int my_rank, comm_sz, provided;

    //funneled since only the main thread makes mpi calls
    MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
    MPI_Comm_rank(MPI_COMM_WORLD, &my_rank);
    MPI_Comm_size(MPI_COMM_WORLD, &comm_sz);

    if (my_rank == 0)
    {
        printf("max uint = %u\n", (0xFFFFFFFF));
        printf("max long long = %llu\n", (0xFFFFFFFFFFFFFFFFULL));
        printf("processes: %d, threads per process: %d\n", comm_sz, NUM_THREADS);
    }

    if(argc != 2)
    {
        if (my_rank == 0)
            fprintf(stderr, "usage: %s <semiprime>\n", argv[0]);
        MPI_Finalize();
        exit(-1);
    }
    SP = strtoull(argv[1], &endptr, 10);

    //start all processes together for timing
    MPI_Barrier(MPI_COMM_WORLD);

    double fstart, fnow;
    struct timespec start, now;
    clock_gettime(CLOCK_MONOTONIC, &start);
    fstart = (double)start.tv_sec  + (double)start.tv_nsec / 1000000000.0;

    //split [0..MAX] evenly over every thread of every process
    int64_t total_threads = (int64_t) comm_sz * NUM_THREADS;
    int64_t local_n = ((int64_t)MAX + 1 + total_threads - 1) / total_threads;

    //this process's results, p1 = ULLONG_MAX means no factor found
    long long count = 0;
    unsigned long long largest = 0, p1 = ULLONG_MAX;

    #pragma omp parallel num_threads(NUM_THREADS) reduction(+:count) reduction(max:largest) reduction(min:p1)
    {
        int64_t thread_id = (int64_t) my_rank * NUM_THREADS + omp_get_thread_num();
        int64_t b_start = thread_id * local_n;
        int64_t b_end = b_start + local_n - 1;
        b_end = (b_end < (int64_t)MAX) ? b_end : (int64_t)MAX;

        if (b_start <= (int64_t)MAX)
        {
            sieve_data t_sd = segmented_sieve((int64_t)MAX, SP, b_start, b_end);
            count += t_sd.count;
            largest = t_sd.largest;
            if (t_sd.found)
                p1 = t_sd.p1;
        }
    }

    //combine results from all processes on rank 0
    //rank 0 waits here for the slowest process, so its timer covers everyone
    MPI_Reduce(&count, &sd.count, 1, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&largest, &sd.largest, 1, MPI_UNSIGNED_LONG_LONG, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&p1, &sd.p1, 1, MPI_UNSIGNED_LONG_LONG, MPI_MIN, 0, MPI_COMM_WORLD);

    clock_gettime(CLOCK_MONOTONIC, &now);
    fnow = (double)now.tv_sec  + (double)now.tv_nsec / 1000000000.0;

    if (my_rank == 0)
    {
        sd.found = (sd.p1 != ULLONG_MAX);
        if (sd.found)
            sd.p2 = SP / sd.p1;

        printf("Sieve completed in:%lf\n", fnow-fstart);

        printf("\nNumber of primes [0..%llu]=%lld\n\n", MAX, sd.count);
        printf("largest prime: %llu\n", sd.largest);

        if(sd.found)
        {
            printf("%llu: factored into %llu, %llu\n", SP, sd.p1, sd.p2);
        }
        else
        {
            printf("No factors of %llu found in range\n", SP);
        }
    }

    MPI_Finalize();
    return 0;
}
