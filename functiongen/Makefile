INCLUDE_DIRS = 
LIB_DIRS = 
CC=gcc 
MPICC=mpicc

CDEFS=
OMP_CFLAGS= -O0 -fopenmp $(INCLUDE_DIRS) $(CDEFS)
#OMP_CFLAGS= -O0 -qopenmp $(INCLUDE_DIRS) $(CDEFS)
CFLAGS= -O0 $(INCLUDE_DIRS) $(CDEFS)
#CFLAGS= -O0 $(INCLUDE_DIRS) $(CDEFS)
LIBS= -lm
MPI_OMP_CFLAGS= -O0 -fopenmp $(INCLUDE_DIRS) $(CDEFS)
HFILES= 
CFILES= timeprofiles.c timeprofiles_omp.c csvtostatic.c sequential_train.c parallel_train.c

SRCS= ${HFILES} ${CFILES}
OBJS= ${CFILES:.c=.o}

all:	timeprofiles_omp csvtostatic timeinterp timeprofiles sequential_train parallel_train

clean:
	-rm -f *.o *.d
	-rm -f timeprofiles timeprofiles_omp csvtostatic timeinterp sequential_train parallel_train
	-rm -f timeprofiles timeprofiles_omp csvtostatic timeinterp sequential_train parallel_train
distclean:
	-rm -f *.o *.d
	-rm -f timeprofiles timeprofiles_omp csvtostatic sequential_train

csvtostatic: csvtostatic.o
	$(CC) $(LDFLAGS) $(CFLAGS) -o $@ $@.o

sequential_train: sequential_train.c
	$(CC) $(LDFLAGS) $(CFLAGS) -o $@ $@.c $(LIBS)

parallel_train: parallel_train.c
	$(CC) $(LDFLAGS) $(OMP_CFLAGS) -o $@ $@.c $(LIBS)

timeprofiles_omp: timeprofiles_omp.c
	$(CC) $(LDFLAGS) $(OMP_CFLAGS) -o $@ $@.c $(LIBS)

timeprofiles: timeprofiles.c
	$(MPICC) $(LDFLAGS) $(MPI_OMP_CFLAGS) -o $@ $@.c $(LIBS)

timeinterp: timeinterp.c
	$(MPICC) $(LDFLAGS) $(MPI_OMP_CFLAGS) -o $@ $@.c $(LIBS)

depend:

.c.o:
	$(CC) $(CFLAGS) -c $<
