INCLUDE_DIRS =
LIB_DIRS     =

CC     = gcc
MPICC  = mpicc

CDEFS  =
CFLAGS = -O3 -g -fopenmp $(INCLUDE_DIRS) $(CDEFS)

LIBS   = -lm

HFILES =
CFILES = parallel_segmented_sieve.c sequential_segmented_sieve.c

SRCS = ${HFILES} ${CFILES}
OBJS = ${CFILES:.c=.o}

all: parallel_segmented_sieve sequential_segmented_sieve

clean:
	-rm -f *.o *.d
	-rm -f parallel_segmented_sieve sequential_segmented_sieve

# ---- Parallel (MPI + OpenMP) ----
parallel_segmented_sieve: parallel_segmented_sieve.o
	$(MPICC) $(LDFLAGS) $(CFLAGS) -o $@ $^ $(LIB_DIRS) $(LIBS)

parallel_segmented_sieve.o: parallel_segmented_sieve.c $(HFILES)
	$(MPICC) $(CFLAGS) -c $< -o $@

# ---- Sequential (OpenMP only, or plain C) ----
sequential_segmented_sieve: sequential_segmented_sieve.o
	$(CC) $(LDFLAGS) $(CFLAGS) -o $@ $^ $(LIB_DIRS) $(LIBS)

depend:

.c.o:
	$(CC) $(CFLAGS) -c $<

.PHONY: all clean depend
