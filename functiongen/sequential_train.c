#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
// For values between 1 second indexed data, use linear interpolation to determine profile value at any "t".
//
// Wikipedia - https://en.wikipedia.org/wiki/Linear_interpolation
//
// This assumes that the profile is "piecewise linear", which is accurate for linear or constant functions, and 
// reasonably accurate for most non-linear functions over small intervals of 1 second.
//
// For high frequency non-linear functions spline and other more advanced curve fitting methods could be used, but
// the piecewise linear assumption is sufficient for CSCI 551 for acceleration profiles given.
//
// The alternative to a look-up table with linear interpolation is direct modeling of a function, but this requires 
// knowledge of the profile function as a linear, polynomial, or transcendental function or combination there-of, and
// this may not be known.

#define DefaultProfile LinProfile
#include "ex6lin.h"
#undef DefaultProfile
#define DefaultProfile NonLinProfile
#include "ex6nonlin.h"
#undef DefaultProfile

// table look-up for acceleration profile given and velocity profile determined
double table_accel(double* profile, int timeidx);
// indirect generation of acceleration or velocity at any time with table interpolation
double faccel(double* profile, double time);

int main()
{
    double time, dt=0.0001; 
    int tsize = (int)(sizeof(LinProfile) / sizeof(double));
    unsigned long integration_steps=(unsigned long) ((double)(tsize-1) / dt + 0.5);
    unsigned long istep=0;
    struct timespec start, end;
    double fstart, fend, tseq;
    double VelLin=0.0, VelNon=0.0, PosLin=0.0, PosNon=0.0, Fprev=0.0, F;
    double t_cross=-1.0, pos_cross=0.0, vlin_cross=0.0, vnon_cross=0.0;

    // **** SEQUENTIAL: integrate both trains together and search F(t) = PosLin(t) - PosNon(t)
    //
    // The trains line up where F changes sign. The exact time inside that step is found by
    // linear interpolation of F between the previous step and this one.
    //
    clock_gettime(CLOCK_MONOTONIC, &start);

    for(istep=1; istep < integration_steps; istep++)
    {
        time = (double)istep * dt;

        VelLin = VelLin + (faccel(LinProfile, time) * dt);
        VelNon = VelNon + (faccel(NonLinProfile, time) * dt);
        PosLin = PosLin + (VelLin * dt);
        PosNon = PosNon + (VelNon * dt);

        F = PosLin - PosNon;
        if(time >= 600.0 && time <= 800.0 && ((Fprev < 0.0) != (F < 0.0)))
        {
            t_cross = time;
            pos_cross = PosLin;
            vlin_cross = VelLin;
            vnon_cross = VelNon;
        }
        Fprev = F;
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    fstart=start.tv_sec + (start.tv_nsec / 1000000000.0);
    fend=end.tv_sec + (end.tv_nsec / 1000000000.0);
    tseq = fend - fstart;

    printf("\nSEQUENTIAL in %lf seconds\n", tseq);
    printf("  final: linear pos = %lf, vel = %lf;  non-linear pos = %lf, vel = %lf\n", PosLin, VelLin, PosNon, VelNon);
    printf("  line-up at t = %.6lf s, position = %.6lf m, vel linear = %.6lf m/s, vel non-linear = %.6lf m/s\n", t_cross, pos_cross, vlin_cross, vnon_cross);
    return 0;
}

// Simple look-up in accleration profile array
//
// Added array bounds check for known size of train arrays
//
double table_accel(double *profile, int timeidx)
{
    long unsigned int tsize = sizeof(LinProfile) / sizeof(double);

    // Check array bounds for look-up table
    if(timeidx >= tsize)
    {
        printf("timeidx=%d exceeds table size = %lu and range %d to %lu\n", timeidx, tsize, 0, tsize-1);
        exit(-1);
    }

    return profile[timeidx];
}


// Simple linear interpolation example for table_accel(t) for any floating point t value
// for a table of accelerations that are 1 second apart in time, evenly spaced in time.
//
// accel[timeidx] <= accel[time] < accel[timeidx_next]
//
//
double faccel(double *profile, double time)
{
    // The timeidx is an index into the known acceleration profile at a time <= time of interest passed in
    //
    // Note that conversion to integer truncates double to next lowest integer value or floor(time)
    //
    int timeidx = (int)time;

    // The timeidx_next is an index into the known acceleration profile at a time > time of interest passed in
    //
    // Note that the conversion to integer truncates double and the +1 is added for ceiling(time)
    //
    int timeidx_next = ((int)time)+1;

    // delta_t = time of interest - time at known value < time
    //
    // For more general case
    // double delta_t = (time - (double)((int)time)) / ((double)(timeidx_next - timeidx);
    //
    // If time in table is always 1 second apart, then we can simplify since (timeidx_next - timeidx) = 1.0 by definition here
    double delta_t = time - (double)((int)time);

    return ( 
               // The accel[time] is a linear value between accel[timeidx] and accel[timeidx_next]
               // 
               // The accel[time] is a value that can be determined by the slope of the interval and accel[timedix] 
               //
               // I.e. accel[time] = accel[timeidx] + ( (accel[timeidx_next] - accel[timeidx]) / ((double)(timeidx_next - timeidx)) ) * delta_t
               //
               //      ((double)(timeidx_next - timeidx)) = 1.0
               // 
               //      accel[time] = accel[timeidx] + (accel[timeidx_next] - accel[timeidx]) * delta_t
               //
               table_accel(profile, timeidx) + ( (table_accel(profile, timeidx_next) - table_accel(profile, timeidx)) * delta_t)
           );
}

