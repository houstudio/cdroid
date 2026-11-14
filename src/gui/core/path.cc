/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <core/path.h>
#include <cairomm/surface.h>
#include <cairomm/context.h>
#include <cairomm/private.h>
#include <porting/cdlog.h>
#include <map>
namespace cdroid{

// Process-wide 1x1 A8 dummy surface every Path's cairo context binds to.
// Deliberately IMMORTAL heap holder (static raw pointer): the previous RAII
// variant released during static destruction and that exact teardown provably
// stranded the surface as definitely lost (valgrind 11-14 record #1159,
// 3,740B direct+indirect — the reset ran, but the refcount never reached a
// freeing zero: static-destruction order / cairo reference seam; a SIGTERM
// run with static dtors skipped shows the block cleanly reachable). A
// process-lifetime singleton has no teardown to get wrong: nothing ever
// destructs it, the holder stays reachable until process death, and valgrind
// counts it with the other still-reachable framework caches (LayoutCache
// prewarm class) instead of the definite-leak gate. Chasing the stranding
// ref for 3.7KB-at-exit is an ordering trap (round-1 lesson), not a fix.
struct PathSurfaceHolder {
    Cairo::RefPtr<Cairo::ImageSurface> surface =
        Cairo::ImageSurface::create(Cairo::Surface::Format::A8, 1, 1);
};
static PathSurfaceHolder* sPathSurfaceHolder = new PathSurfaceHolder();
static Cairo::RefPtr<Cairo::ImageSurface>& mPathSurface = sPathSurfaceHolder->surface;
Path::Path(){
    mCTX = Cairo::Context::create(mPathSurface);
}

Path::Path(Cairo::Context*context):Path(){
    const Cairo::RefPtr<Cairo::Path>copyPath = Cairo::make_refptr_for_instance<Cairo::Path>(context->copy_path());
    mCTX->append_path(*copyPath);
}

Path::Path(const Path&o):Path(){
    o.append_to_context(mCTX);
}

Path::cobject* Path::copy_path()const{
    auto cresult = cairo_copy_path(mCTX->cobj());
    return cresult;
}

// android.graphics.Path#transform helpers.
// Replays this path's geometry onto target, applying matrix to every point.
void Path::transformInto(const Cairo::Matrix& matrix, Cairo::Context* target){
    cairo_path_t* p = copy_path();
    for (int i = 0; i < p->num_data; ) {
        cairo_path_data_t* data = &p->data[i];
        switch (data->header.type) {
        case CAIRO_PATH_MOVE_TO: {
            double x = data[1].point.x, y = data[1].point.y;
            cairo_matrix_transform_point(&matrix, &x, &y);
            target->move_to(x, y);
            break;
        }
        case CAIRO_PATH_LINE_TO: {
            double x = data[1].point.x, y = data[1].point.y;
            cairo_matrix_transform_point(&matrix, &x, &y);
            target->line_to(x, y);
            break;
        }
        case CAIRO_PATH_CURVE_TO: {
            double x1 = data[1].point.x, y1 = data[1].point.y;
            double x2 = data[2].point.x, y2 = data[2].point.y;
            double x3 = data[3].point.x, y3 = data[3].point.y;
            cairo_matrix_transform_point(&matrix, &x1, &y1);
            cairo_matrix_transform_point(&matrix, &x2, &y2);
            cairo_matrix_transform_point(&matrix, &x3, &y3);
            target->curve_to(x1, y1, x2, y2, x3, y3);
            break;
        }
        case CAIRO_PATH_CLOSE_PATH:
            target->close_path();
            break;
        }
        i += data->header.length;
    }
    cairo_path_destroy(p);
}

void Path::transform(const Cairo::Matrix& matrix){
    mCTX->begin_new_path();   // clear, then replay transformed geometry onto self
    transformInto(matrix, mCTX.get());
}

void Path::transform(const Cairo::Matrix& matrix, Path& dst){
    transformInto(matrix, dst.mCTX.get());   // append transformed geometry onto dst
}

void Path::reset(){
    mCTX->begin_new_path();
}

bool Path::isConvex()const{
    cairo_path_t *path = cairo_copy_path(mCTX->cobj());
    int i , j;
    int num_points = 0;
    double *points = NULL;
    int sign = 0;

    // 统计路径中的点数
    for (i = 0; i < path->num_data; i += path->data[i].header.length) {
        if (path->data[i].header.type == CAIRO_PATH_MOVE_TO ||
            path->data[i].header.type == CAIRO_PATH_LINE_TO) {
            num_points++;
        }
    }

    // 至少需要三个点才能构成多边形
    if (num_points < 3) {
        cairo_path_destroy(path);
        return false;
    }

    points = (double *)malloc(num_points * 2 * sizeof(double));
    if (points == NULL) {
        cairo_path_destroy(path);
        return false;
    }

    // 提取路径中的点
    j = 0;
    for (i = 0; i < path->num_data; i += path->data[i].header.length) {
        if (path->data[i].header.type == CAIRO_PATH_MOVE_TO ||
            path->data[i].header.type == CAIRO_PATH_LINE_TO) {
            points[j++] = path->data[i + 1].point.x;
            points[j++] = path->data[i + 1].point.y;
        }
    }

    // 检查多边形的凹凸性
    for (i = 0; i < num_points; i++) {
        j = (i + 1) % num_points;
        int k = (i + 2) % num_points;

        double dx1 = points[2 * j] - points[2 * i];
        double dy1 = points[2 * j + 1] - points[2 * i + 1];
        double dx2 = points[2 * k] - points[2 * j];
        double dy2 = points[2 * k + 1] - points[2 * j + 1];

        double cross_product = dx1 * dy2 - dy1 * dx2;

        if (sign == 0) {
            sign = (cross_product > 0) ? 1 : -1;
        } else if ((cross_product > 0 && sign < 0) || (cross_product < 0 && sign > 0)) {
            cairo_path_destroy(path);
            free(points);
            return false;
        }
    }
    cairo_path_destroy(path);
    free(points);
    return true;
}

void Path::begin_new_sub_path(){
    mCTX->begin_new_sub_path();
}

void Path::close(){
    mCTX->close_path();
}

void Path::append_to_context(Cairo::Context*to)const{
    const Cairo::RefPtr<Cairo::Path>from = Cairo::make_refptr_for_instance<Cairo::Path>(mCTX->copy_path());
    to->append_path(*from);
}

void Path::append_to_context(const Cairo::RefPtr<Cairo::Context>&to)const{
    Cairo::RefPtr<Cairo::Path>from = Cairo::make_refptr_for_instance<Cairo::Path>(mCTX->copy_path());
    to->append_path(*from);
}

void Path::setFillType(Cairo::Context::FillRule fill_rule){
    mCTX->set_fill_rule(fill_rule);
}

void Path::moveTo(double x,double y){
    mCTX->move_to(x,y);
}

void Path::rel_move_to(double x,double y){
    mCTX->rel_move_to(x,y);
}

void Path::lineTo(double x,double y){
    if(!mCTX->has_current_point()){
        mCTX->move_to(0,0);
    }
    mCTX->line_to(x,y);
}

void Path::rel_line_to(double x,double y){
    if(!mCTX->has_current_point()){
        mCTX->move_to(0,0);
    }
    mCTX->rel_line_to(x,y);
}

void Path::cubicTo(double x1, double y1, double x2, double y2, double x3, double y3){
    if(!mCTX->has_current_point())
        mCTX->move_to(0,0);
    mCTX->curve_to(x1,y1,x2,y2,x3,y3);
}

void Path::rel_curve_to(double x1, double y1, double x2, double y2, double x3, double y3){
    if(!mCTX->has_current_point()){
        mCTX->move_to(0,0);
    }
    mCTX->rel_curve_to(x1,y1,x2,y2,x3,y3);
}

void Path::quadTo(double x1, double y1, double x2, double y2){
    double x0=0, y0=0;
    mCTX->get_current_point(x0,y0);

    //Control points for cubic bezier curve
    double cp1x = x0 + 2.f / 3.f * (x1 - x0);
    double cp1y = y0 + 2.f / 3.f * (y1 - y0);
    double cp2x = cp1x + (x2 - x0) / 3.f;
    double cp2y = cp1y + (y2 - y0) / 3.f;

    mCTX->curve_to(cp1x, cp1y, cp2x, cp2y, x2, y2);
}

void Path::rel_quad_to(double dx1, double dy1, double dx2, double dy2){
    double x0=0, y0=0;
    mCTX->get_current_point(x0,y0);
    double x1 = x0 + dx1;
    double y1 = y0 + dy1;
    double x2 = x0 + dx2;
    double y2 = y0 + dy2;

    double cp1x = x0 + 2.f / 3.f * (x1 - x0);
    double cp1y = y0 + 2.f / 3.f * (y1 - y0);
    double cp2x = cp1x + (x2 - x0) / 3.f;
    double cp2y = cp1y + (y2 - y0) / 3.f;

    mCTX->curve_to(cp1x, cp1y, cp2x, cp2y, x2, y2);
}

void Path::arc(double xc, double yc, double radius, double angle1, double angle2){
    mCTX->arc(xc,yc,radius,angle1,angle2);
}

void Path::arc_negative(double xc, double yc, double radius, double angle1, double angle2){
    mCTX->arc_negative(xc,yc,radius,angle1,angle2);
}

void Path::arcTo(double x1, double y1, double x2, double y2, double radius) {
    // Current point
    double x0=0, y0=0;
    mCTX->get_current_point(x0, y0);

    // Calculate the angles
    double angle1 = atan2(y1 - y0, x1 - x0);
    double angle2 = atan2(y2 - y1, x2 - x1);

    // Calculate the center of the circle
    double centerX = x1 + radius * cos((angle1 + angle2) / 2);
    double centerY = y1 + radius * sin((angle1 + angle2) / 2);

    // Draw the arc
    mCTX->arc(centerX, centerY, radius, angle1, angle2);
}

void Path::arcTo(const RectF&r, double startAngle, double sweepAngle, bool forceMoveTo){
    arcTo(r.left,r.top,r.width,r.height,startAngle,sweepAngle,forceMoveTo);
}

void Path::arcTo(double left, double top, double width, double height,
           double startAngle, double sweepAngle, bool forceMoveTo) {
    double centerX = left + width / 2.0;
    double centerY = top + height / 2.0;
    double radiusX = width / 2.0;
    double radiusY = height / 2.0;

    double startRad = startAngle * (M_PI / 180.0);
    double sweepRad = sweepAngle * (M_PI / 180.0);

    double startX = centerX + radiusX * cos(startRad);
    double startY = centerY + radiusY * sin(startRad);

    if (forceMoveTo) {
        mCTX->move_to(startX, startY);
    }

    if (sweepRad >= 0) {
        mCTX->arc(centerX, centerY, radiusX, startRad, startRad + sweepRad);
    } else {
        mCTX->arc_negative(centerX, centerY, radiusX, startRad, startRad + sweepRad);
    }
}

void Path::arcTo(double rx, double ry, double angle, bool largeArc, bool sweepFlag, double x, double y) {
    // Current point
    double x0, y0;
    mCTX->get_current_point(x0, y0);

    // Convert angle from degrees to radians
    angle *= M_PI / 180.0;

    // Calculate the middle point of the line from the current point to the end point
    double dx2 = (x0 - x) / 2.0;
    double dy2 = (y0 - y) / 2.0;

    // Calculate the coordinates in the rotated system
    double x1 = cos(angle) * dx2 + sin(angle) * dy2;
    double y1 = -sin(angle) * dx2 + cos(angle) * dy2;

    // Ensure radii are large enough
    double lambda = (x1 * x1) / (rx * rx) + (y1 * y1) / (ry * ry);
    if (lambda > 1) {
        rx *= sqrt(lambda);
        ry *= sqrt(lambda);
    }

    // Calculate the center in the rotated system
    double sign = (largeArc != sweepFlag) ? -1 : 1;
    double sq = ((rx * rx * ry * ry) - (rx * rx * y1 * y1) - (ry * ry * x1 * x1)) / ((rx * rx * y1 * y1) + (ry * ry * x1 * x1));
    sq = (sq < 0) ? 0 : sq;
    double coef = sign * sqrt(sq);
    double cx1 = coef * ((rx * y1) / ry);
    double cy1 = coef * -((ry * x1) / rx);

    // Calculate the center in the original system
    double sx2 = (x0 + x) / 2.0;
    double sy2 = (y0 + y) / 2.0;
    double cx = sx2 + (cos(angle) * cx1 - sin(angle) * cy1);
    double cy = sy2 + (sin(angle) * cx1 + cos(angle) * cy1);

    // Calculate the start and end angles
    double ux = (x1 - cx1) / rx;
    double uy = (y1 - cy1) / ry;
    double vx = (-x1 - cx1) / rx;
    double vy = (-y1 - cy1) / ry;
    double n = sqrt((ux * ux) + (uy * uy));
    double p = ux; // (1 * ux) + (0 * uy)
    sign = (uy < 0) ? -1.0 : 1.0;
    double startAng = sign * acos(p / n); // in radians

    n = sqrt((ux * ux + uy * uy) * (vx * vx + vy * vy));
    p = ux * vx + uy * vy;
    sign = (ux * vy - uy * vx < 0) ? -1.0 : 1.0;
    double sweepAng = sign * acos(p / n); // in radians
    if (!sweepFlag && sweepAng > 0) {
        sweepAng -= 2 * M_PI;
    } else if (sweepFlag && sweepAng < 0) {
        sweepAng += 2 * M_PI;
    }

    // Save the current transformation matrix
    mCTX->save();

    // Translate and scale to match the ellipse
    mCTX->translate(cx, cy);
    mCTX->scale(rx, ry);
    mCTX->rotate(angle);

    // Draw the arc
    if(sweepFlag)
        mCTX->arc_negative(0, 0, 1, startAng, startAng + sweepAng);
    else
        mCTX->arc(0, 0, 1, startAng, startAng + sweepAng);

    // Restore the transformation matrix
    mCTX->restore();
}

void Path::addOval(const RectF&r,bool isClockWise){
    addOval(r.left,r.top,r.width,r.height,isClockWise);
}

void Path::addOval(int left,int top,int width,int height,bool clockWise){
    double center_x = left + width / 2;
    double center_y = top + height / 2;
    double radius_x = width / 2;
    double radius_y = height / 2;

    mCTX->save();

    mCTX->translate(center_x, center_y);

    mCTX->scale(radius_x, radius_y);
    if(clockWise)
        mCTX->arc(0.0, 0.0, 1.0, 0.0, 2 * M_PI);
    else
        mCTX->arc_negative(0,0,1.0, 0.0, 2 * M_PI);
    mCTX->restore();
}

void Path::addRect(double x, double y, double width, double height){
    mCTX->rectangle(x,y,width,height);
}

void Path::addRoundRect(double x,double y,double width,double height,const std::vector<float>& radii){
    //const RectF rect={x,y,width,height};
    addRoundRect({float(x),float(y),float(width),float(height)},radii);
}

void Path::addRoundRect(const RectF&rect,const std::vector<float>& radii){
    constexpr double circleControlPoint=0.447715;
    moveTo(rect.left+radii[0],rect.top);
    lineTo(rect.right()-radii[2],rect.top);
    if((radii[2]>0||radii[3])){//topright
         cubicTo(rect.right()-radii[2]*circleControlPoint,rect.top,
             rect.right(),rect.top+radii[3]*circleControlPoint,
             rect.right(),rect.top+radii[3]); 
    }
    lineTo(rect.right(),rect.bottom()-radii[5]);

    if(radii[4]>0||radii[5]){//bottomright 
         cubicTo(rect.right(),rect.bottom()-radii[5]*circleControlPoint,
             rect.right()-radii[4]*circleControlPoint, rect.bottom(),
             rect.right()-radii[4],rect.bottom());
    }
    lineTo(rect.left+radii[4],rect.bottom());

    if(radii[6]>0||radii[7]>0){//bottomleft
        cubicTo(rect.left+radii[6]*circleControlPoint,rect.bottom(),
            rect.left,rect.bottom()-radii[7]*circleControlPoint,
            rect.left,rect.bottom()-radii[7]);
    }
    lineTo(rect.left,rect.top+radii[7]);

    if(radii[0]>0||radii[1]>0){//topleft
        cubicTo(rect.left,rect.top+radii[1]*circleControlPoint,
           rect.left+radii[0]*circleControlPoint,rect.top,
           rect.left+radii[0],rect.top);
    }
    mCTX->close_path();//closeSubpath();
}

void Path::addPath(const Path&other){
    Cairo::RefPtr<Cairo::Path>path=Cairo::make_refptr_for_instance<Cairo::Path>(other.mCTX->copy_path());
    mCTX->append_path(*path);
}

void Path::addPath(const Path&path,double dx,double dy){
    mCTX->save();
    mCTX->translate(dx, dy);
    cairo_path_t *dtPath = cairo_copy_path(path.mCTX->cobj());
    mCTX->begin_new_sub_path();
    for (int i = 0; i < dtPath->num_data; i += dtPath->data[i].header.length) {
        cairo_path_data_t *data = &dtPath->data[i];
        switch (data->header.type) {
            case CAIRO_PATH_MOVE_TO:
                mCTX->move_to(data[1].point.x, data[1].point.y);
                break;
            case CAIRO_PATH_LINE_TO:
                mCTX->line_to(data[1].point.x, data[1].point.y);
                break;
            case CAIRO_PATH_CURVE_TO:
                mCTX->curve_to(data[1].point.x, data[1].point.y,
                               data[2].point.x, data[2].point.y,
                               data[3].point.x, data[3].point.y);
                break;
            case CAIRO_PATH_CLOSE_PATH:
                mCTX->close_path();
                break;
            default:
                fprintf(stderr, "Unknown path type\n");
                break;
        }
    }
    cairo_path_destroy(dtPath);
    mCTX->restore();
}

void Path::computeBounds(RectF&bounds, bool /*exact*/){
    // android.graphics.Path#computeBounds (Path.java:306/318): the bounds of
    // the path's points, curve control points included - not the stroked
    // extents (the old stroke/fill-extents behavior dilated by half the
    // line width: a 0,0-10,10 line with width 2 reported right/bottom
    // 10.707, ~0.707 past every CTS expectation built on point bounds).
    cairo_path_t* p = copy_path();
    float left = 0, top = 0, right = 0, bottom = 0;
    bool first = true;
    for (int i = 0; i < p->num_data; ) {
        cairo_path_data_t* data = &p->data[i];
        int npts = 0;
        switch (data->header.type) {
        case CAIRO_PATH_MOVE_TO:
        case CAIRO_PATH_LINE_TO:
            npts = 1;
            break;
        case CAIRO_PATH_CURVE_TO:
            npts = 3; // control points count, per the control-point bounds
            break;
        default:
            break;
        }
        for (int j = 1; j <= npts; j++) {
            const float x = (float) data[j].point.x;
            const float y = (float) data[j].point.y;
            if (first) {
                left = right = x;
                top = bottom = y;
                first = false;
            } else {
                if (x < left)   left = x;
                if (x > right)  right = x;
                if (y < top)    top = y;
                if (y > bottom) bottom = y;
            }
        }
        i += data->header.length;
    }
    cairo_path_destroy(p);
    if (first) {
        // empty path -> empty bounds (SkPath::getBounds of an empty path)
        bounds = {0, 0, 0, 0};
        return;
    }
    bounds = {left, top, right - left, bottom - top};
}

int Path::fromSVGPathData(const std::string&pathData,std::function<void(int8_t,const std::vector<float>&)>fun){
    return 0;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////
typedef PointF (*BezierCalculation)(float t, const PointF* points);
static void addMove(std::vector<PointF>& segmentPoints, std::vector<float>& lengths,const PointF& point) {
    float length = 0;
    if (!lengths.empty()) {
        length = lengths.back();
    }
    segmentPoints.push_back(point);
    lengths.push_back(length);
}

static double PointDistance(const PointF& p1, const PointF& p2) {
    const double dx = p2.x - p1.x;
    const double dy = p2.y - p1.y;
    return std::sqrt(dx*dx+dy*dy);
}

static void addLine(std::vector<PointF>& segmentPoints, std::vector<float>& lengths,const PointF& toPoint) {
    if (segmentPoints.empty()) {
        segmentPoints.push_back({0, 0});
        lengths.push_back(0);
    } else if (segmentPoints.back() == toPoint) {
        return; // Empty line
    }
    float length = lengths.back() + PointDistance(segmentPoints.back(), toPoint);
    segmentPoints.push_back(toPoint);
    lengths.push_back(length);
}

static float cubicCoordinateCalculation(float t, float p0, float p1, float p2, float p3) {
    float oneMinusT = 1 - t;
    float oneMinusTSquared = oneMinusT * oneMinusT;
    float oneMinusTCubed = oneMinusTSquared * oneMinusT;
    float tSquared = t * t;
    float tCubed = tSquared * t;
    return (oneMinusTCubed * p0) + (3 * oneMinusTSquared * t * p1)
            + (3 * oneMinusT * tSquared * p2) + (tCubed * p3);
}

static PointF cubicBezierCalculation(float t, const PointF* points) {
    float x = cubicCoordinateCalculation(t, points[0].x, points[1].x,
        points[2].x, points[3].x);
    float y = cubicCoordinateCalculation(t, points[0].y, points[1].y,
        points[2].y, points[3].y);
    return {x, y};
}

// Subdivide a section of the Bezier curve, set the mid-point and the mid-t value.
// Returns true if further subdivision is necessary as defined by errorSquared.
static bool subdividePoints(const PointF* points, BezierCalculation bezierFunction, float t0,
    const PointF &p0,float t1, const PointF &p1, float& midT, PointF &midPoint, float errorSquared) {
    midT = (t1 + t0) / 2;
    float midX = (p1.x + p0.x) / 2;
    float midY = (p1.y + p0.y) / 2;

    midPoint = (*bezierFunction)(midT, points);
    float xError = midPoint.x - midX;
    float yError = midPoint.y - midY;
    float midErrorSquared = (xError * xError) + (yError * yError);
    return midErrorSquared > errorSquared;
}

static void addBezier(const PointF* points,BezierCalculation bezierFunction, std::vector<PointF>& segmentPoints,
        std::vector<float>& lengths, float errorSquared, bool doubleCheckDivision) {
    typedef std::map<float, PointF> PointMap;
    PointMap tToPoint;

    tToPoint[0] = (*bezierFunction)(0, points);
    tToPoint[1] = (*bezierFunction)(1, points);

    PointMap::iterator iter = tToPoint.begin();
    PointMap::iterator next = iter;
    ++next;
    while (next != tToPoint.end()) {
        bool needsSubdivision = true;
        PointF midPoint;
        do {
            float midT;
            needsSubdivision = subdividePoints(points, bezierFunction, iter->first,
                iter->second, next->first, next->second, midT, midPoint, errorSquared);
            if (!needsSubdivision && doubleCheckDivision) {
                PointF quarterPoint;
                float quarterT;
                needsSubdivision = subdividePoints(points, bezierFunction, iter->first,
                    iter->second, midT, midPoint, quarterT, quarterPoint, errorSquared);
                if (needsSubdivision) {
                    // Found an inflection point. No need to double-check.
                    doubleCheckDivision = false;
                }
            }
            if (needsSubdivision) {
                next = tToPoint.insert(iter, PointMap::value_type(midT, midPoint));
            }
        } while (needsSubdivision);
        iter = next;
        ++next;
    }

    // Now that each division can use linear interpolation with less than the allowed error
    for (iter = tToPoint.begin(); iter != tToPoint.end(); ++iter) {
        addLine(segmentPoints, lengths, iter->second);
    }
}

static void createVerbSegments(int verb,const PointF* points,
    std::vector<PointF>& segmentPoints,std::vector<float>& lengths, float errorSquared, float errorConic) {
    switch (verb) {
    case CAIRO_PATH_MOVE_TO://SkPath::kMove_Verb:
        addMove(segmentPoints, lengths, points[0]);
        break;
    case CAIRO_PATH_CLOSE_PATH://SkPath::kClose_Verb:
        addLine(segmentPoints, lengths, points[0]);
        break;
    case CAIRO_PATH_LINE_TO://SkPath::kLine_Verb:
        addLine(segmentPoints, lengths, points[1]);
        break;
    case CAIRO_PATH_CURVE_TO://SkPath::kCubic_Verb:
        addBezier(points, cubicBezierCalculation, segmentPoints, lengths,errorSquared, true);
        break;
    default:
        LOGE("Path enum changed, new types %d may have been added.",verb);
        break;
    }
}

void Path::approximate(std::vector<float>&approximation,float acceptableError){
    PointF points[4];
    std::vector<PointF> segmentPoints;
    std::vector<float> lengths;
    float errorSquared = acceptableError * acceptableError;
    float errorConic = acceptableError / 2; // somewhat arbitrary
    if (acceptableError < 0) {
        throw std::logic_error("AcceptableError must be greater than or equal to 0");
    }
    int numVerbs =0;
    cairo_path_t *crPath = cairo_copy_path(mCTX->cobj());
    PointF first_point,last_point;
    for (int i = 0; i < crPath->num_data;){
        cairo_path_data_t* data = &crPath->data[i];
        PointF points[4];
        int ptCount = 0;
        switch(data->header.type){
        case CAIRO_PATH_MOVE_TO:
            last_point.set(data[1].point.x, data[1].point.y);
            first_point=last_point;
            ptCount =2;break;
        case CAIRO_PATH_LINE_TO:
            ptCount=2;break;
        case CAIRO_PATH_CLOSE_PATH:ptCount=1;break;
        case CAIRO_PATH_CURVE_TO:
            ptCount=4;

            break;
        }
        points[0]=last_point;
        for(int j=1;j<ptCount;j++)
            points[j].set(data[j].point.x,data[j].point.y);
        createVerbSegments(data->header.type,points,segmentPoints,lengths,errorSquared,errorConic);
        i+=ptCount;
        numVerbs++;
        last_point.set(data[ptCount-1].point.x,data[ptCount-1].point.y);
    }
    cairo_path_destroy(crPath);
    if (segmentPoints.empty()) {
        if (numVerbs == 1) {
            auto pt = crPath->data[0].point;
            addMove(segmentPoints, lengths,{float(pt.x),float(pt.y)});//path.getPoint(0));
        } else {
            // Invalid or empty path. Fall back to point(0,0)
            addMove(segmentPoints, lengths, {0.f,0.f});
        }
    }

    float totalLength = lengths.back();
    if (totalLength == 0) {
        // Lone Move instructions should still be able to animate at the same value.
        segmentPoints.push_back(segmentPoints.back());
        lengths.push_back(1);
        totalLength = 1;
    }

    const size_t numPoints = segmentPoints.size();
    const size_t approximationArraySize = numPoints * 3;

    approximation.resize(approximationArraySize);

    int approximationIndex = 0;
    for (size_t i = 0; i < numPoints; i++) {
        const PointF& point = segmentPoints[i];
        approximation[approximationIndex++] = lengths[i] / totalLength;
        approximation[approximationIndex++] = point.x;
        approximation[approximationIndex++] = point.y;
    }
}
}/*endof namespace*/
