#ifndef FHPOINTTOOLS_H
#define FHPOINTTOOLS_H

/*
 * Tools for sets of points (Vector/Points), with a k-d tree (nanoflann, external/nanoflann, header only):
 *  - PointClusters: clusters of points that lie close together (DBSCAN: points with at least min_points within a
 *    distance, and the points they reach), for example landslide inventories, damage reports or buildings
 *  - NearestNeighbours: the distance to the nearest point and the mean distance to the k nearest, and the nearest
 *    neighbour index of Clark and Evans (clustered below 1, regular above 1) with its z score
 *  - SpatialOutliers: points whose value differs from that of their k nearest neighbours (the z score against the
 *    mean and standard deviation of the neighbours), for example rain gauges or sensors that measure wrong
 * Other shapes than points take the middle of their bounding box. Distances are in the units of the coordinates.
 * fhknn::Index is the k-d tree, for use in other code.
 */

#include <vector>
#include <string>
#include <memory>
#include <cmath>
#include <algorithm>
#include <numeric>
#include "../external/nanoflann/nanoflann.hpp"
#include "fhgisutil.h"

namespace fhknn
{

// points in the plane for nanoflann
struct Cloud
{
    std::vector<double> x, y;
    size_t kdtree_get_point_count() const { return x.size(); }
    double kdtree_get_pt(size_t i, size_t d) const { return d == 0? x[i] : y[i]; }
    template<class B> bool kdtree_get_bbox(B &) const { return false; }
};

// a k-d tree of points: the k nearest, and the points within a distance
class Index
{
public:
    using Tree = nanoflann::KDTreeSingleIndexAdaptor<nanoflann::L2_Simple_Adaptor<double,Cloud>,Cloud,2,size_t>;
    Cloud cloud;
    std::unique_ptr<Tree> tree;

    void Build(const std::vector<double> & x, const std::vector<double> & y)
    {
        cloud.x = x;
        cloud.y = y;
        tree = std::make_unique<Tree>(2,cloud,nanoflann::KDTreeSingleIndexAdaptorParams(16));
        tree->buildIndex();
    }
    size_t Size() const { return cloud.x.size(); }
    // the k nearest points (sorted by distance; distances, not squared)
    size_t Nearest(double x, double y, size_t k, std::vector<size_t> & idx, std::vector<double> & dist) const
    {
        k = std::min(k,Size());
        idx.assign(k,0);
        dist.assign(k,0.0);
        if(k == 0 || !tree) return 0;
        double q[2] = {x,y};
        size_t n = tree->knnSearch(q,k,idx.data(),dist.data());
        idx.resize(n);
        dist.resize(n);
        for(double & d : dist) d = std::sqrt(d);
        return n;
    }
    // the points within a distance (index, distance), sorted by distance
    size_t Within(double x, double y, double r, std::vector<std::pair<size_t,double>> & out) const
    {
        out.clear();
        if(!tree) return 0;
        double q[2] = {x,y};
        std::vector<nanoflann::ResultItem<size_t,double>> m;
        nanoflann::SearchParameters sp;
        sp.sorted = true;
        (void)(tree->radiusSearch(q,r * r,m,sp));
        for(const auto & it : m) out.push_back({it.first,std::sqrt(it.second)});
        return out.size();
    }
};

// DBSCAN: the cluster of every point (1, 2, ...; 0: noise)
inline std::vector<int> Dbscan(const Index & ix, double eps, size_t min_points, int & clusters)
{
    size_t n = ix.Size();
    std::vector<int> label(n,-1);
    std::vector<std::pair<size_t,double>> nb, nb2;
    clusters = 0;
    for(size_t i = 0; i < n; i++)
    {
        if(label[i] != -1) continue;
        ix.Within(ix.cloud.x[i],ix.cloud.y[i],eps,nb);
        if(nb.size() < min_points) { label[i] = 0; continue; }
        int c = ++clusters;
        label[i] = c;
        std::vector<size_t> seeds;
        for(const auto & q : nb) if(q.first != i) seeds.push_back(q.first);
        for(size_t s = 0; s < seeds.size(); s++)
        {
            size_t j = seeds[s];
            if(label[j] == 0) label[j] = c;
            if(label[j] != -1) continue;
            label[j] = c;
            ix.Within(ix.cloud.x[j],ix.cloud.y[j],eps,nb2);
            if(nb2.size() >= min_points) for(const auto & q : nb2) if(label[q.first] <= 0) seeds.push_back(q.first);
        }
    }
    return label;
}

} // namespace fhknn

namespace fhpoints
{

// the points of the features of the first layer that have one (index of the feature)
struct Points
{
    std::vector<double> x, y;
    std::vector<int> fid;
    ShapeLayer * layer = nullptr;
};
inline Points PointsOf(ShapeFile * s)
{
    Points p;
    if(s == nullptr || s->GetLayerCount() == 0) return p;
    p.layer = s->GetLayer(0);
    std::vector<int> fid;
    std::vector<fhgis::XY> xy = fhgis::FeaturePoints(s,&fid);
    int n0 = p.layer->GetFeatureCount();
    for(size_t i = 0; i < xy.size() && (int)(i) < n0; i++)
    {
        if(!std::isfinite(xy[i].first) || !std::isfinite(xy[i].second)) continue;
        p.x.push_back(xy[i].first);
        p.y.push_back(xy[i].second);
        p.fid.push_back(fid[i]);
    }
    return p;
}

// a copy of the features of the points (shapes and attributes), with attributes added
inline ShapeFile * CopyOf(ShapeFile * s, const Points & p, const std::vector<std::string> & add, ShapeLayer *& l)
{
    ShapeFile * o = fhgis::NewLayerLike(s,{},l);
    fhgis::AddAttributesOf(p.layer,l);
    for(const std::string & a : add) if(l->GetAttributeIndex(a) < 0) l->AddAttribute(a,ATTRIBUTE_TYPE_FLOAT64);
    for(int fi : p.fid)
    {
        Feature * f = p.layer->GetFeature(fi);
        Feature * nf = new Feature();
        for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
        int id = l->AddFeature(nf);
        fhgis::CopyAttributes(p.layer,fi,l,id);
    }
    return o;
}

} // namespace fhpoints

// (defined in fhpointtools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterPointTools();

#endif // FHPOINTTOOLS_H
