/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
***********************************************************************/

#include <algorithm>
#include <iostream>
#include <cmath>
#include <cassert>
#include <cstdio>

#include "Projection.h"


//-----------------------------------------------------------------------------------------
Projection_libproj::Projection_libproj(int code, int w, int h, double cx, double cy, double scale)
    : Projection(w,h, cx,cy, scale)
{
    setProjection(code);
    CX = cx;
    CY = cy;
    Projection_libproj::setScale(scale); // virtual function call in CTOR
//    setCenterPosition(cx, cy);
}
//-----------------------------------------------------------------------------------------
Projection_libproj::Projection_libproj(const Projection_libproj &model)
    : Projection(model.getW(),model.getH(), model.getCX(),model.getCY(),model.getScale())
{
    setProjection(model.currentProj);
    CX = model.getCX();
    CY = model.getCY();
    Projection_libproj::setScale(model.getScale());
//    setCenterPosition(model.getCX(),model.getCY());
}
//-----------------------------------------------------------------------------------------
void Projection_libproj::setProjection(int code)
{
    const char *params[20];
    int nbpar=0;
    switch (code)
    {
        case PROJ_UTM :
            nbpar = 0;
            params[nbpar++] = "proj=utm";
            cylindrical = false;
            break;
        case PROJ_CENTRAL_CYL:
            nbpar = 0;
            params[nbpar++] = "proj=cc";
            cylindrical = true;
            break;
        case PROJ_EQU_CYL:
            nbpar = 0;
            params[nbpar++] = "proj=eqc";
            cylindrical = true;
            break;
        case PROJ_MILLER :
            // Miller
            nbpar = 0;
            params[nbpar++] = "proj=mill";
            cylindrical = true;
            break;
        case PROJ_LAMBERT_CONF_CON :
            // Lambert Conformal Conic
            nbpar = 0;
            params[nbpar++] = "proj=lcc";
            params[nbpar++] = "lat_1=80N";
            params[nbpar++] = "lat_2=20N";
            params[nbpar++] = "lon_0=0W";
            cylindrical = false;
            break;
        case PROJ_MERCATOR :
        default :
            // Mercator
            nbpar = 0;
            params[nbpar++] = "proj=merc";
            cylindrical = true;
            break;
    }
    params[nbpar++] = "ellps=WGS84";
    params[nbpar++] = "no_defs";
    params[nbpar++] = "over";	// allow longitude > 180Â°
#ifdef ACCEPT_USE_OF_DEPRECATED_PROJ_API_H
    libProj = pj_init(nbpar, (char **)params);
    if (!libProj)
        printf("proj error: %s\n", pj_strerrno(pj_errno));
#else
    libProj = proj_create_argv(PJ_DEFAULT_CTX, nbpar, (char **)params);
    if (!libProj)
        printf("proj error: %s\n", proj_errno_string(proj_errno(libProj)));
#endif
    assert(libProj);
    currentProj = code;
//	libProj->over = 1;		// allow longitude > 180°
//printf("Projection: %s\n", libProj->descr);
}

//-----------------------------------------------------------------------------------------
Projection_libproj::~Projection_libproj()
{
    if (libProj != nullptr) {
#ifdef ACCEPT_USE_OF_DEPRECATED_PROJ_API_H
        pj_free(libProj);
#else
        proj_destroy(libProj);
#endif
    }
}

//-------------------------------------------------------------------------------
void Projection_libproj::map2screen(double x, double y, int *i, int *j) const
{
#ifdef ACCEPT_USE_OF_DEPRECATED_PROJ_API_H
    projUV data, res;
#else
    PJ_COORD data, res;
#endif
    if (y <= -90.0)
        y = -90.0+1e-5;
    if (y >= 90.0)
        y = 90.0-1e-5;
#ifdef ACCEPT_USE_OF_DEPRECATED_PROJ_API_H
    data.v =  y * DEG_TO_RAD;
    data.u =  x * DEG_TO_RAD;
    res = pj_fwd(data, libProj);
    *i =  toPixel (W/2.0 + scale * (res.u/111319.0-CX));
    *j =  toPixel (H/2.0 - scale * (res.v/111319.0-CY));
#else
    // proj_create() works in radians, like the old API did.
    data = proj_coord (proj_torad (x), proj_torad (y), 0, 0);
    res = proj_trans(libProj, PJ_FWD, data);
    *i =  toPixel (W/2.0 + scale * (res.uv.u/111319.0-CX));
    *j =  toPixel (H/2.0 - scale * (res.uv.v/111319.0-CY));
#endif
    //printf("PROJ   map2screen (%f %f) -> (%3d %3d)\n", x,y, *i,*j);
}

//-------------------------------------------------------------------------------
// The projection units are the forward-projected coordinates map2screen()
// scales and offsets:  screen = (W/2 + scale*(u-CX), H/2 - scale*(v-CY)).
// They depend on the projection (created once, with fixed parameters) but not
// on the view centre or scale, so geometry in this space stays valid across
// pans and zooms.
void Projection_libproj::projUnits(double x, double y, double *u, double *v) const
{
#ifdef ACCEPT_USE_OF_DEPRECATED_PROJ_API_H
    projUV data, res;
#else
    PJ_COORD data, res;
#endif
    if (y <= -90.0)
        y = -90.0+1e-5;
    if (y >= 90.0)
        y = 90.0-1e-5;
#ifdef ACCEPT_USE_OF_DEPRECATED_PROJ_API_H
    data.v =  y * DEG_TO_RAD;
    data.u =  x * DEG_TO_RAD;
    res = pj_fwd(data, libProj);
    *u = res.u / 111319.0;
    *v = res.v / 111319.0;
#else
    // proj_create() works in radians, like the old API did.
    data = proj_coord (proj_torad (x), proj_torad (y), 0, 0);
    res = proj_trans(libProj, PJ_FWD, data);
    *u = res.uv.u / 111319.0;
    *v = res.uv.v / 111319.0;
#endif
}

//-------------------------------------------------------------------------------
void Projection_libproj::screenScales(double *sx, double *sy) const
{
    *sx = scale;
    *sy = scale;
}


//-------------------------------------------------------------------------------
void Projection_libproj::screen2map(int i, int j, double *x, double *y) const
{
#ifdef ACCEPT_USE_OF_DEPRECATED_PROJ_API_H
    projUV data, res;
    data.u =  ((i-W/2.0)/scale+ CX)*111319.0 ;
    data.v =  ((H/2.0-j)/scale+ CY)*111319.0 ;
    res = pj_inv(data, libProj);
    *x = (double)(res.u*RAD_TO_DEG);
    *y = (double)(res.v*RAD_TO_DEG);
#else
    // All four values: with a rubbish height or time (not a number) PROJ
    // answers that no point is a number, and the map collapsed now and then.
    PJ_COORD data, res;
    data = proj_coord (((i-W/2.0)/scale+ CX)*111319.0,
                       ((H/2.0-j)/scale+ CY)*111319.0, 0, 0);
    res = proj_trans(libProj, PJ_INV, data);
    *x = proj_todeg (res.uv.u);
    *y = proj_todeg (res.uv.v);
#endif
    //printf("PROJ   screen2map (%3d %3d) -> (%f %f)\n", i,j, *x,*y);
}
//--------------------------------------------------------------
void Projection_libproj::setMapPointInScreen(double x, double y, int pi, int pj)
{
    while (x > 180.0)
        x -= 360.0;
    while (x < -180.0)
        x += 360.0;
    double u, v;
    projUnits(x, y, &u, &v);
    CX = u - (pi - W/2.0)/scale;
    CY = v + (pj - H/2.0)/scale;
    updateBoundaries();
}

//--------------------------------------------------------------
// The scale that shows the whole area, and the area in the middle. Computed in
// projection units: a search by trial through screen2map() went wrong, down to
// the smallest scale, when the area reached 180 degrees or a pole.
void Projection_libproj::setVisibleArea(double x0, double y0, double x1, double y1)
{
    if (x0 > x1)
        std::swap(x0, x1);
    if (y0 > y1)
        std::swap(y0, y1);
    if (x1 == x0)
        x1 = x0+0.1;
    if (y1 == y0)
        y1 = y0+0.1;

    // The poles are at infinity in some projections: an area that contains one
    // is shown up to the last latitude that makes sense there.
    double limit = 89.9;
    if (currentProj == PROJ_MERCATOR)
        // For the whole Earth up to 85 degrees, half of the window would be Antarctica and Arctic.
        limit = y0 < -75 && y1 > 75 ? 75 : 85;
    else if (currentProj == PROJ_CENTRAL_CYL)
        limit = 72;
    if (y0 < limit && y1 > limit)
        y1 = limit;
    if (y1 > -limit && y0 < -limit)
        y0 = -limit;

    double u0, v0, u1, v1;
    projUnits(x0, y0, &u0, &v0);
    projUnits(x1, y1, &u1, &v1);
    const double du = fabs(u1-u0), dv = fabs(v1-v0);
    if (!(du > 0) || !(dv > 0) || !std::isfinite(du) || !std::isfinite(dv))
        return;
    CX = (u0+u1)/2;
    CY = (v0+v1)/2;
    setScale(std::min(W/du, H/dv));
}

//--------------------------------------------------------------
void Projection_libproj::setScale(double sc)
{
    double scaleall;
    
    scaleall = 0.4; // scaleall = Zoom sur la terre entière (limite max)
    
    scale = sc;
    if (scale < scaleall)
        scale = scaleall;
    if (scale > scalemax)
        scale = scalemax;
    updateBoundaries();
//printf("setScale(%f) -> scale=%f\n", sc,scale);
}

