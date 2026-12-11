#ifndef FULLFLOOD_KINEMATIC_H
#define FULLFLOOD_KINEMATIC_H

/*
 * Flow in channels along a drainage network (ldd) as a kinematic wave
 *
 * The cross section of the water in a channel follows from its discharge by Manning: A = alpha Q^0.6 (a rectangular
 * channel of the width, alpha from the roughness, the slope and the wetted perimeter). In a time step the discharge
 * of every cell is the solution of the implicit, backward in time and space, kinematic wave
 *     dt/dx Q + alpha Q^0.6 = dt/dx Qin + alpha Qold^0.6 + dt q
 * with Qin the new discharge of the cells that drain into it and q the lateral inflow (here the losses, 0 or less). It
 * is solved with Newton's method, from a linearised first guess. The cells are solved in the order of the network:
 * every cell after all cells upstream of it, network by network from each outlet (ldd 5).
 *
 *   FlowKinematic           one time step: from the water heights to the new water heights of the channels
 *   FHKinematicDischarge    the new discharge of one cell
 *   FHKinematicNetwork      the new discharges of all cells that drain to one outlet
 *   FHChannelLeavesModel    whether the water at the end of a channel leaves the model (a pit at the edge)
 *
 * The networks are solved from their ends: every channel cell that drains to no channel cell. Only at the edge of the
 * model (a pit on the border of the grid or beside cells without elevation) does the water leave; at an end inside
 * the model (a pit inside, or a cell without a channel below it) it stays in the last cell, above the channel depth,
 * and the exchange with the 2D flow puts it on the surface there. (Before, the water of a network that ended inside
 * the model was lost: a river could vanish at the first gap of its channel.)
 */

#include <cmath>
#include <vector>
#include <algorithm>
#include "../algorithms/rasteralgorithms/ldd.h"

#ifndef GRAV
#define GRAV 9.81
#endif

// the new discharge of a cell (m3/s): the root of dt/dx Q + alpha Q^b = dt/dx Qin + alpha Qold^b + dt q (b = 0.6)
//  inflow      the new discharge of the cells upstream (m3/s)
//  previous    the discharge of the cell at the start of the step (m3/s)
//  lateral     the inflow along the cell per meter (m2/s; negative for losses)
//  alpha       of A = alpha Q^b
inline static double FHKinematicDischarge(double inflow, double previous, double lateral, double alpha, double dt, double dx)
{
    const double b = 0.6;
    const double tolerance = 1e-12;
    const double smallest = 1e-7;
    const int max_steps = 100;

    const double k = dt/dx;
    //the water of the cell at the end of the step, per meter (m2): all of it lost, no flow
    const double volume = k*inflow + alpha*pow(previous,b) + dt*lateral;
    if(volume < 0)
    {
        return(0);
    }

    //first guess: the equation linearised around the mean discharge of the step
    double flow;
    if(previous + inflow > 0)
    {
        double slope = alpha*b*pow(((previous + inflow)/2),b - 1);
        flow = (k*inflow + previous*slope + dt*lateral)/(k + slope);
        flow = std::max(flow,0.0);
    }else
    {
        flow = 0;
    }
    flow = std::isnan(flow)? 0.0 : std::max(flow,0.0);
    if(flow < smallest)
    {
        return(0);
    }

    //Newton steps, until the residual is negligible
    double residual = 1.0;
    int step = 0;
    do
    {
        residual = k*flow + alpha*pow(flow,b) - volume;
        double gradient = k + alpha*b*pow(flow,b - 1);
        flow -= residual/gradient;
        flow = std::isnan(flow)? 0.0 : std::max(flow,0.0);
        step++;
    } while(fabs(residual) > tolerance && step < max_steps);

    return flow;
}

// the cell (r, c) of the ldd drains into the cell (tr, tc)
inline static bool FHDrainsInto(GeoMapf * ldd, int r, int c, int tr, int tc)
{
    static const int step_c[10] = {0, -1, 0, 1, -1, 0, 1, -1, 0, 1};
    static const int step_r[10] = {0, 1, 1, 1, 0, 0, 0, -1, -1, -1};
    if(!INSIDE(ldd,r,c) || pcr::isMV(ldd->data[r][c]))
    {
        return false;
    }
    int dir = (int)(ldd->data[r][c]);
    if(dir < 1 || dir > 9)
    {
        return false;
    }
    return r + step_r[dir] == tr && c + step_c[dir] == tc;
}

// the water at the end of a channel leaves the model: a pit (ldd 5) on the border of the grid or beside a cell without
// an ldd (outside the area of the model)
inline static bool FHChannelLeavesModel(GeoMapf * ldd, int r, int c)
{
    if(!INSIDE(ldd,r,c) || pcr::isMV(ldd->data[r][c]) || (int)(ldd->data[r][c]) != 5)
    {
        return false;
    }
    if(r == 0 || c == 0 || r == ldd->nrRows() - 1 || c == ldd->nrCols() - 1)
    {
        return true;
    }
    for(int dr = -1; dr <= 1; dr++)
    {
        for(int dc = -1; dc <= 1; dc++)
        {
            if(INSIDE(ldd,r + dr,c + dc) && pcr::isMV(ldd->data[r + dr][c + dc]))
            {
                return true;
            }
        }
    }
    return false;
}

// a cell of the channels: an ldd and a width
inline static bool FHIsChannelCell(GeoMapf * ldd, GeoMapf * width, int r, int c)
{
    return INSIDE(ldd,r,c) && !pcr::isMV(ldd->data[r][c]) && width->data[r][c] > 1e-6;
}

// the end of a network of channels: a channel cell that drains to no channel cell (a pit, the edge, or a cell without
// a channel)
inline static bool FHIsChannelEnd(GeoMapf * ldd, GeoMapf * width, int r, int c)
{
    static const int step_c[10] = {0, -1, 0, 1, -1, 0, 1, -1, 0, 1};
    static const int step_r[10] = {0, 1, 1, 1, 0, 0, 0, -1, -1, -1};
    if(!FHIsChannelCell(ldd,width,r,c))
    {
        return false;
    }
    int dir = (int)(ldd->data[r][c]);
    if(dir < 1 || dir > 9 || dir == 5)
    {
        return true;
    }
    return !FHIsChannelCell(ldd,width,r + step_r[dir],c + step_c[dir]);
}

// the new discharges (Qn) of all cells that drain to the outlet (r0, c0), from the old discharges (Q), the lateral
// inflow (q) and alpha; Qn is missing (MV) for the cells that are not solved yet
inline static void FHKinematicNetwork(int r0, int c0, GeoMapf * ldd, GeoMapf * Q, GeoMapf * Qn, GeoMapf * q, GeoMapf * alpha, float dx, double dt)
{
    //(the 8 neighbours in the order of the ldd directions, 1 to 9 without 5)
    static const int around_c[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
    static const int around_r[8] = {1, 1, 1, 0, 0, -1, -1, -1};

    //a cell is solved when the cells upstream of it are: until then they go on the stack above it
    FHCellStack todo = {{r0,c0}};
    while(!todo.empty())
    {
        const FHCellRC at = todo.back();
        bool ready = true;
        for(int k = 0; k < 8; k++)
        {
            int r = at.r + around_r[k], c = at.c + around_c[k];
            if(FHDrainsInto(ldd,r,c,at.r,at.c) && pcr::isMV(Qn->data[r][c]))
            {
                todo.push_back({r,c});
                ready = false;
            }
        }
        if(!ready)
        {
            continue;
        }
        //all water from upstream is known: the discharge of this cell
        double inflow = 0.0;
        for(int k = 0; k < 8; k++)
        {
            int r = at.r + around_r[k], c = at.c + around_c[k];
            if(FHDrainsInto(ldd,r,c,at.r,at.c))
            {
                inflow += Qn->data[r][c];
            }
        }
        Qn->data[at.r][at.c] = FHKinematicDischarge(inflow,Q->data[at.r][at.c],q->data[at.r][at.c],alpha->data[at.r][at.c],dt,dx);
        todo.pop_back();
    }
}

// one time step of the channels: the water heights H (m) of the cells of the ldd with a width (m) become discharges,
// the kinematic wave gives the new discharges (Qn), and these the new water heights (in Q). Alpha and infil are work
// grids (infil: the losses, 0).
inline static void FlowKinematic(GeoMapf * LDD, GeoMapf * Slope, GeoMapf * Width, float man, GeoMapf * H, GeoMapf * Q, float dt, float dx, GeoMapf * Alpha, GeoMapf * Qn, GeoMapf * infil)
{
    const int rows = Alpha->nrRows(), cols = Alpha->nrCols();
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            Q->data[r][c] = 0.0;
            Alpha->data[r][c] = 0.0;
            Qn->data[r][c] = 0.0;
            infil->data[r][c] = 0.0;
        }
    }

    //from the height to the discharge: Manning in a rectangular channel
    const double b = 0.6;
    const double two_thirds = 2.0/3.0;
    const double inv_b = 1.0/b;
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            if(pcr::isMV(LDD->data[r][c]) || !(Width->data[r][c] > 1e-6))
            {
                continue;
            }
            double depth = H->data[r][c];
            double width = Width->data[r][c];
            double root_slope = sqrt(sin(atan(std::max(Slope->data[r][c],1e-12f))));
            double perimeter = width + 2.0*depth;
            double area = width*depth;
            Alpha->data[r][c] = std::pow(man/root_slope*std::pow(perimeter,two_thirds),b);
            if(Alpha->data[r][c] > 0)
            {
                Q->data[r][c] = std::pow(area/Alpha->data[r][c],inv_b);
            }else
            {
                Q->data[r][c] = 0;
            }
            Q->data[r][c] = std::max(1e-6f,Q->data[r][c]);
            //(not solved yet)
            pcr::setMV(Qn->data[r][c]);
        }
    }

    //the new discharges, network by network from their ends (the channel cells that drain to no channel cell)
    for(int r = 0; r < LDD->nrRows(); r++)
    {
        for(int c = 0; c < LDD->nrCols(); c++)
        {
            if(FHIsChannelEnd(LDD,Width,r,c))
            {
                FHKinematicNetwork(r,c,LDD,Q,Qn,infil,Alpha,dx,dt);
            }
        }
    }

    //back to the water height: A/width with A = alpha Qn^0.6
    for(int r = 0; r < LDD->nrRows(); r++)
    {
        for(int c = 0; c < LDD->nrCols(); c++)
        {
            if(pcr::isMV(LDD->data[r][c]) || !(Width->data[r][c] > 1e-6))
            {
                continue;
            }
            if(pcr::isMV(Qn->data[r][c]))
            {
                //(not reached from an end, as a cycle in the ldd: the water stays where it is)
                Qn->data[r][c] = 0.0f;
                Q->data[r][c] = H->data[r][c];
                continue;
            }
            Q->data[r][c] = (Alpha->data[r][c]*pow(Qn->data[r][c],0.6))/Width->data[r][c];
            if(std::isnan(Q->data[r][c]))
            {
                Q->data[r][c] = 0;
            }
            //the end of a network inside the model: what flows out stays in the cell (above the channel depth, the
            //exchange puts it on the 2D surface), only at the edge does it leave the model
            if(FHIsChannelEnd(LDD,Width,r,c) && !FHChannelLeavesModel(LDD,r,c))
            {
                Q->data[r][c] += Qn->data[r][c]*dt/(Width->data[r][c]*dx);
            }
        }
    }
}

#endif // FULLFLOOD_KINEMATIC_H
