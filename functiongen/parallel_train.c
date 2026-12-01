#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <omp.h>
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

#define DefaultProfile LinearProfile
#include "ex6lin.h"
#undef DefaultProfile
#define DefaultProfile NonlinearProfile
#include "ex6nonlin.h"
#undef DefaultProfile

#define NUM_THREADS (2)

// table look-up for acceleration profile given and velocity profile determined
double table_accel(double* profile, int timeidx);
// indirect generation of acceleration or velocity at any time with table interpolation
double faccel(double* profile, double time);

int main()
{
    double time, dt=0.0001; 
    int tsize = (int)(sizeof(LinearProfile) / sizeof(double));
    unsigned long integration_steps=(unsigned long) ((double)(tsize-1) / dt + 0.5);
  
    unsigned long istep=0, train=0;
    struct timespec t_start, t_end;
    double fstart, fend, tpar;
    double velLinear=0.0, velNonlinear=0.0, posLinear=0.0, posNonlinear=0.0;
    double timeLinedup=-1.0, posLinedup=0.0, velLinearLinedup=0.0, velNonlinearLinedup=0.0;

    //range for storing velocity and position for range 600-800 with according stepsize
    unsigned long start = (unsigned long)(600.0 / dt + 0.5) - 1;   
    unsigned long end   = (unsigned long)(800.0 / dt + 0.5) + 1; 
    unsigned long steps = end - start;  

    //allocate memory to hold velocity and position for each train 
    double *VelLinear    = malloc(steps * sizeof(double));
    double *VelNonlinear = malloc(steps * sizeof(double));
    double *PosLinear    = malloc(steps * sizeof(double));
    double *PosNonlinear = malloc(steps * sizeof(double));

    clock_gettime(CLOCK_MONOTONIC, &t_start);

//split integration of each train into seperate threads
#pragma omp parallel for num_threads(NUM_THREADS) private(istep,time)
    for(train = 0; train < 2; train++)
    {
        double vel = 0.0, pos = 0.0;

        if(train == 0) 
        {
            for(istep = 1; istep < integration_steps; istep++)
            {
                time = (double)istep * dt;
                vel = vel + (faccel(LinearProfile, time) * dt);
                pos = pos + (vel * dt);
                //only store values within range of lineup
                if(istep >= start && istep < end)
                {
                    VelLinear[istep - start] = vel;
                    PosLinear[istep - start] = pos;
                }
            }
            velLinear = vel;
            posLinear = pos;
        }
        else            
        {
            for(istep = 1; istep < integration_steps; istep++)
            {
                time = (double)istep * dt;
                vel = vel + (faccel(NonlinearProfile, time) * dt);
                pos = pos + (vel * dt);
                //only store values within range of lineup
                if(istep >= start && istep < end)
                {
                    VelNonlinear[istep - start] = vel;
                    PosNonlinear[istep - start] = pos;
                }
            }
            velNonlinear = vel;
            posNonlinear = pos;
        }
    }

    //find lined up train values
    for(istep = start + 1; istep < end; istep++)
    {
        unsigned long i = istep - start;   
        time = (double)istep * dt;
        //multiply the gap of the trains until negative indicating lineup
        if((PosLinear[i-1] - PosNonlinear[i-1]) * (PosLinear[i] - PosNonlinear[i]) < 0.0)
        {
            timeLinedup = time;
            posLinedup = PosLinear[i];
            velLinearLinedup = VelLinear[i];
            velNonlinearLinedup = VelNonlinear[i];
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &t_end);
    fstart=t_start.tv_sec + (t_start.tv_nsec / 1000000000.0);
    fend=t_end.tv_sec + (t_end.tv_nsec / 1000000000.0);
    tpar = fend - fstart;

    printf("\nDone in %lf seconds\n", tpar);
    printf("linear train pos = %lf, linear train vel = %lf;  non-linear train pos = %lf, non-linear vel = %lf\n", posLinear, velLinear, posNonlinear, velNonlinear);
    printf("lined up at %.6lf s, lined up at pos = %.6lf m, lined up linear train vel = %.6lf, lined up non-linear train vel = %.6lf\n", timeLinedup, posLinedup, velLinearLinedup, velNonlinearLinedup);
    
    free(VelLinear);
    free(VelNonlinear);
    free(PosLinear);
    free(PosNonlinear);
    return 0;
}

// Simple look-up in accleration profile array
//
// Added array bounds check for known size of train arrays
//
double table_accel(double *profile, int timeidx)
{
    long unsigned int tsize = sizeof(LinearProfile) / sizeof(double);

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

