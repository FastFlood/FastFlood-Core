// The registration of the tools of fhpointtools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhpointtools.h"

void FHRegisterPointTools()
{
    using namespace fhgis;
    const std::string cat = "Vector/Points";

    Add("PointClusters","Clusters of points (DBSCAN)",cat,"Clusters of points that lie close together (DBSCAN): a point with at least min_points points (itself included) within the distance starts or grows a cluster, and the points it reaches join it; other points are noise (cluster 0). Attributes cluster and cluster_size; for example clusters of landslides, damage reports or buildings. Other shapes than points: the middle of their bounding box. Distance in the units of the coordinates.",
        {"cluster","clusters","dbscan","hotspot","density","grouping","points"},
        {ParamData("points","The points","Shapes"),ParamNumber("distance","Distance within which points are neighbours",100.0,0.0),ParamInteger("min_points","Points within the distance for a core point (itself included)",5,1,100000)},
        {ToolOutput("clusters","Shapes","The points with cluster and cluster_size")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"points","points");
            if(s == nullptr) return false;
            double eps = ctx.args.GetNumber("distance",100.0);
            if(!(eps > 0)) { ctx.error = "The distance must be larger than 0"; return false; }
            fhpoints::Points p = fhpoints::PointsOf(s);
            if(p.x.empty()) { ctx.error = "No points"; return false; }
            fhknn::Index ix;
            ix.Build(p.x,p.y);
            int nc = 0;
            std::vector<int> lab = fhknn::Dbscan(ix,eps,(size_t)(std::max(1.0,ctx.args.GetNumber("min_points",5))),nc);
            std::vector<int> size((size_t)(nc) + 1,0);
            for(int c : lab) size[(size_t)(std::max(0,c))]++;
            ShapeLayer * l = nullptr;
            ShapeFile * o = fhpoints::CopyOf(s,p,{"cluster","cluster_size"},l);
            for(size_t i = 0; i < lab.size(); i++)
            {
                l->SetFeatureAttribute((int)(i),"cluster",(double)(lab[i]));
                l->SetFeatureAttribute((int)(i),"cluster_size",lab[i] > 0? (double)(size[(size_t)(lab[i])]) : 0.0);
            }
            char b[160];
            std::snprintf(b,sizeof(b),"%d clusters; %d of %zu points are noise",nc,size[0],lab.size());
            ctx.Log(b);
            ctx.result_text = b;
            ctx.Output(o,"clusters","Clusters of points","PointClusters");
            return true;
        });

    Add("NearestNeighbours","Nearest neighbours",cat,"For every point the distance to the nearest other point (nn_dist, and nn_fid: its feature number) and the mean distance to the k nearest (nn_mean). The result gives the nearest neighbour index of Clark and Evans for the extent of the points: the mean nearest distance divided by the one expected for random points (below 1: clustered, about 1: random, above 1: regular), with its z score. Distance in the units of the coordinates.",
        {"nearest neighbour","nearest neighbor","knn","k nearest","clark evans","spacing","distance","pattern"},
        {ParamData("points","The points","Shapes"),ParamInteger("k","Number of neighbours for the mean distance",5,1,1000)},
        {ToolOutput("neighbours","Shapes","The points with nn_dist, nn_fid and nn_mean")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"points","points");
            if(s == nullptr) return false;
            fhpoints::Points p = fhpoints::PointsOf(s);
            if(p.x.size() < 2) { ctx.error = "At least 2 points"; return false; }
            size_t k = (size_t)(std::max(1.0,ctx.args.GetNumber("k",5)));
            fhknn::Index ix;
            ix.Build(p.x,p.y);
            ShapeLayer * l = nullptr;
            ShapeFile * o = fhpoints::CopyOf(s,p,{"nn_dist","nn_fid","nn_mean"},l);
            std::vector<size_t> idx;
            std::vector<double> dist;
            double sum = 0;
            for(size_t i = 0; i < p.x.size(); i++)
            {
                //(the point itself is the first)
                size_t n = ix.Nearest(p.x[i],p.y[i],k + 1,idx,dist);
                double nn = NAN, mean = 0;
                int nf = -1, m = 0;
                for(size_t j = 0; j < n; j++)
                {
                    if(idx[j] == i) continue;
                    if(nf < 0) { nn = dist[j]; nf = p.fid[idx[j]]; }
                    if(m < (int)(k)) { mean += dist[j]; m++; }
                }
                l->SetFeatureAttribute((int)(i),"nn_dist",nn);
                l->SetFeatureAttribute((int)(i),"nn_fid",(double)(nf));
                l->SetFeatureAttribute((int)(i),"nn_mean",m > 0? mean / m : NAN);
                if(std::isfinite(nn)) sum += nn;
            }
            //Clark and Evans for the bounding box of the points
            double x0 = *std::min_element(p.x.begin(),p.x.end()), x1 = *std::max_element(p.x.begin(),p.x.end());
            double y0 = *std::min_element(p.y.begin(),p.y.end()), y1 = *std::max_element(p.y.begin(),p.y.end());
            double n = (double)(p.x.size()), area = std::max(1e-12,(x1 - x0) * (y1 - y0));
            double obs = sum / n, expd = 0.5 / std::sqrt(n / area), se = 0.26136 / std::sqrt(n * n / area);
            char b[200];
            std::snprintf(b,sizeof(b),"mean nearest distance %.4g; Clark-Evans index %.3f (%s), z %.2f",obs,obs / expd,obs / expd < 0.9? "clustered" : (obs / expd > 1.1? "regular" : "near random"),(obs - expd) / se);
            ctx.Log(b);
            ctx.result_text = b;
            ctx.Output(o,"neighbours","Nearest neighbours","NearestNeighbours");
            return true;
        });

    Add("SpatialOutliers","Spatial outliers",cat,"Points whose value (a number attribute) differs from the values of their k nearest neighbours: z_local = (value - mean of the neighbours) / standard deviation of the neighbours (at least a small part of the spread of all values); outlier = 1 where |z_local| is above the threshold. For the checking of rain gauges, sensors or samples. Attributes local_mean, local_sd, z_local and outlier.",
        {"outlier","outliers","anomaly","quality control","qc","rain gauges","sensors","local","neighbours","knn"},
        {ParamData("points","The points","Shapes"),ParamText("attribute","The number attribute",""),ParamInteger("k","Number of neighbours",8,2,1000),ParamNumber("threshold","|z| above which a point is an outlier",3.0,0.0)},
        {ToolOutput("outliers","Shapes","The points with local_mean, local_sd, z_local and outlier")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"points","points");
            if(s == nullptr) return false;
            std::string a = ctx.args.GetText("attribute","");
            fhpoints::Points all = fhpoints::PointsOf(s);
            if(all.layer == nullptr || all.layer->GetAttributeIndex(a) < 0) { ctx.error = "Give a number attribute of the points (attribute=...)"; return false; }
            //(only the points with a value)
            fhpoints::Points p;
            p.layer = all.layer;
            std::vector<double> v;
            for(size_t i = 0; i < all.x.size(); i++)
            {
                double z = Attribute(all.layer,a,all.fid[i],NAN);
                if(!std::isfinite(z)) continue;
                p.x.push_back(all.x[i]); p.y.push_back(all.y[i]); p.fid.push_back(all.fid[i]); v.push_back(z);
            }
            size_t k = (size_t)(std::max(2.0,ctx.args.GetNumber("k",8)));
            if(v.size() < k + 1) { ctx.error = "Too few points with a value for " + std::to_string(k) + " neighbours"; return false; }
            double gm = std::accumulate(v.begin(),v.end(),0.0) / v.size(), gs = 0;
            for(double z : v) gs += (z - gm) * (z - gm);
            gs = std::sqrt(gs / v.size());
            double th = ctx.args.GetNumber("threshold",3.0);
            fhknn::Index ix;
            ix.Build(p.x,p.y);
            ShapeLayer * l = nullptr;
            ShapeFile * o = fhpoints::CopyOf(s,p,{"local_mean","local_sd","z_local","outlier"},l);
            std::vector<size_t> idx;
            std::vector<double> dist;
            int out = 0;
            for(size_t i = 0; i < v.size(); i++)
            {
                size_t n = ix.Nearest(p.x[i],p.y[i],k + 1,idx,dist);
                double m = 0, q = 0;
                int c = 0;
                for(size_t j = 0; j < n && c < (int)(k); j++) if(idx[j] != i) { m += v[idx[j]]; q += v[idx[j]] * v[idx[j]]; c++; }
                m /= std::max(1,c);
                double sd = std::sqrt(std::max(0.0,q / std::max(1,c) - m * m));
                //(neighbours with nearly the same values: not every small difference is an outlier)
                double sd2 = std::max(sd,0.1 * gs + 1e-12);
                double z = (v[i] - m) / sd2;
                bool isout = std::fabs(z) > th;
                out += isout;
                l->SetFeatureAttribute((int)(i),"local_mean",m);
                l->SetFeatureAttribute((int)(i),"local_sd",sd);
                l->SetFeatureAttribute((int)(i),"z_local",z);
                l->SetFeatureAttribute((int)(i),"outlier",isout? 1.0 : 0.0);
            }
            char b[160];
            std::snprintf(b,sizeof(b),"%d outliers of %zu points (|z| > %g against %zu neighbours)",out,v.size(),th,k);
            ctx.Log(b);
            ctx.result_text = b;
            ctx.Output(o,"outliers","Spatial outliers","SpatialOutliers");
            return true;
        });
}
