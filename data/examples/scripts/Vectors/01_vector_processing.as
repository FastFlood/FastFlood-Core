// Vectors: buffer, select by location and attribute, field calculator, join by location, dissolve, distances, saving
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Shapes buildings = LoadVector(D("buildings.geojson"));
    Shapes river = LoadVector(D("river.geojson"));
    Shapes districts = LoadVector(D("districts.geojson"));

    // a zone of 150 m along the river, and the buildings in it
    Shapes zone = Buffer(river, 150);
    Shapes near = SelectByLocation(buildings, zone);
    Print(near.GetFeatureCount() + " of " + buildings.GetFeatureCount() + " buildings are within 150 m of the river");

    // tall buildings, the floor area of every building, the district of every building
    Shapes tall = SelectByAttribute(buildings, "height >= 9");
    Shapes measured = GeometryAttributes(buildings);
    Shapes floors = FieldCalculator(measured, "floor_area", "area * floors");
    Shapes joined = SpatialJoin(floors, districts);

    // the distance of every building to the river, and all buildings of one use as one shape
    Shapes distance = NearestDistance(buildings, river);
    Shapes by_use = Dissolve(buildings, "use");

    // save a result as a GeoPackage
    SaveVector(near, O("buildings_near_river.gpkg"));

    DataAdd("Zone along the river", zone, "Vectors");
    DataAdd("Buildings", joined, "Vectors");
    DataAdd("Buildings near the river", near, "Vectors");
    MapShow("Zone along the river");
    MapShow("Buildings");
    MapShow("Buildings near the river");
    MapZoomToLayer("Buildings near the river");
}
