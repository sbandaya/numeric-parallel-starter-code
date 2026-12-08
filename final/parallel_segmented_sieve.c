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

//static number of omp threads per mpi process (per node)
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
//my_rank and comm_sz are used to give each mpi process its share of the range
//no longer uses bitmap required in basic implementation lowering memory requirements
sieve_data segmented_sieve(int64_t limit, unsigned long long SP, int my_rank, int comm_sz)
{
    // intialize sieve_data
    sieve_data sd = {0,0,0,0,0};

    //only primes up to sqrt(limit) needed for cross off
    int64_t sqrt_limit = (int64_t) sqrt((double) limit);

    //intialize segment size which must not be lower than the sqrt(limit)
    int64_t segment_size = (sqrt_limit > L1D_CACHE_SIZE) ? sqrt_limit : L1D_CACHE_SIZE;

    // we sieve primes >= 3
    int64_t i = 3;
    int64_t s = 3;

    //allocate memory for small numbers/primes shared by all threads
    //sieve and multiples are allocated per thread in the parallel region
    char *is_prime = malloc((size_t) (sqrt_limit + 1));
    int64_t *primes = malloc((size_t) (sqrt_limit + 1) * sizeof(int64_t));
    size_t nprimes = 0;

    if (!is_prime || !primes)
    {
        perror("malloc");
        MPI_Abort(MPI_COMM_WORLD, -1);
    }

    //mark all numbers up to sqrt(limit) as prime
    memset(is_prime, 1, (size_t) (sqrt_limit + 1));

    // generate sieving primes using simple sieve of Eratosthenes
    //done once up front since workers can start in the middle of the range
    for (; i * i <= sqrt_limit; i += 2)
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
    //multiples are set per thread since each thread starts at a different low
    for (; s <= sqrt_limit; s += 2)
    {
        if (is_prime[s])
        {
            primes[nprimes] = s;
            nprimes++;
        }
    }

    //split range evenly over every thread on every process, local_n = numbers per thread
    int64_t total_threads = (int64_t) comm_sz * NUM_THREADS;
    int64_t local_n = (limit + 1 + total_threads - 1) / total_threads;

    //results combined across threads by omp reduction
    long long count = 0;
    unsigned long long largest = 0;
    unsigned long long p1 = ULLONG_MAX; //ULLONG_MAX = no factor found

    //account for 2 since sieve only looks at odd numbers
    //only rank 0 so 2 is counted once
    if (my_rank == 0 && limit >= 2)
    {
        count = 1;
        largest = 2;
        if (SP % 2 == 0)
        {
            p1 = 2;
        }
    }

    //each thread sieves its own block, results summed/maxed/mined at the end
    #pragma omp parallel num_threads(NUM_THREADS) reduction(+:count) reduction(max:largest) reduction(min:p1)
    {
        //unique thread id across all processes
        int64_t thread_id = (int64_t) my_rank * NUM_THREADS + omp_get_thread_num();

        //this thread's block = [start, end]
        int64_t start = thread_id * local_n;
        int64_t end = start + local_n - 1;
        end = (end < limit) ? end : limit;

        //allocate memory for numbers/multiples needed for the segment (private to thread)
        char *sieve = malloc((size_t) segment_size);
        int64_t *multiples = malloc((nprimes + 1) * sizeof(int64_t));
        int found = 0;

        if (!sieve || !multiples)
        {
            perror("malloc");
            MPI_Abort(MPI_COMM_WORLD, -1);
        }

        //skip empty blocks at the end of the range
        if (start <= limit)
        {
            //first odd multiple of each prime to cross off in this block
            //starts at p*p or the first multiple >= start, whichever is larger
            for (size_t k = 0; k < nprimes; k++)
            {
                int64_t p = primes[k];
                int64_t first = ((start + p - 1) / p) * p;
                if (first < p * p)
                    first = p * p;
                if ((first & 1) == 0)
                    first += p;
                multiples[k] = first - start;
            }

            //first odd number in this block, 1 is not prime so start at 3
            int64_t n = (start < 3) ? 3 : (start | 1);

            //marks off non primes per segment in this thread's block
            for (int64_t low = start; low <= end; low += segment_size)
            {
                //mark all numbers in current segment as prime
                memset(sieve, 1, (size_t) segment_size);

                // current segment = [low, high]
                int64_t high = low + segment_size - 1;
                high = (high < end) ? high : end;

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
                        //check for prime factors and update thread's results
                        count++;
                        largest = (unsigned long long) n;
                        if(!found && SP % (unsigned long long) n == 0)
                        {
                            if ((unsigned long long) n < p1)
                                p1 = (unsigned long long) n;
                            found = 1;
                        }
                    }
                }
            }
        }

        free(sieve);
        free(multiples);
    }

    //this process's results, combined across processes in main
    sd.count = count;
    sd.largest = largest;
    sd.p1 = p1;

    free(is_prime);
    free(primes);
    return sd;
}

int main(int argc, char *argv[])
{
    unsigned long long SP; // semiprime
    char *endptr;
    sieve_data local_sd; //this process's results
    sieve_data sd; //combined results on rank 0
    int my_rank, comm_sz, provided;
    double t_start, t_end, local_t, max_t;

    //funneled since only the main thread makes mpi calls
    MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
    MPI_Comm_rank(MPI_COMM_WORLD, &my_rank);
    MPI_Comm_size(MPI_COMM_WORLD, &comm_sz);

    if(argc != 2)
    {
        if (my_rank == 0)
            fprintf(stderr, "usage: %s <semiprime>\n", argv[0]);
        MPI_Finalize();
        exit(-1);
    }
    SP = strtoull(argv[1], &endptr, 10);

    //only rank 0 prints
    if (my_rank == 0)
    {
        printf("max uint = %u\n", (0xFFFFFFFF));
        printf("max long long = %llu\n", (0xFFFFFFFFFFFFFFFFULL));
        printf("processes: %d, threads per process: %d\n", comm_sz, NUM_THREADS);
    }

    //start all processes together for timing
    MPI_Barrier(MPI_COMM_WORLD);
    t_start = MPI_Wtime();

    local_sd = segmented_sieve((int64_t)MAX, SP, my_rank, comm_sz);

    //combine results from all processes on rank 0
    MPI_Reduce(&local_sd.count, &sd.count, 1, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&local_sd.largest, &sd.largest, 1, MPI_UNSIGNED_LONG_LONG, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&local_sd.p1, &sd.p1, 1, MPI_UNSIGNED_LONG_LONG, MPI_MIN, 0, MPI_COMM_WORLD);

    t_end = MPI_Wtime();
    local_t = t_end - t_start;
    //slowest process determines total time
    MPI_Reduce(&local_t, &max_t, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    if (my_rank == 0)
    {
        //factor found if any thread lowered p1
        sd.found = (sd.p1 != ULLONG_MAX);
        if (sd.found)
            sd.p2 = SP / sd.p1;

        printf("Sieve completed in:%lf\n", max_t);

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
