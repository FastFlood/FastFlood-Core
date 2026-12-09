// The outputs of tools keep the coordinate system of their inputs (ToolContext::Output with
// DataTypeInfo::inherit_reference): many algorithms make their result with the size and cells of an input but not its
// coordinate system, and the output on that grid gets it from the input; an output on another grid does not.

#include <gtest/gtest.h>
#include <any>
#include <memory>
#include "test_helpers.h"
#include "common/registry/toolregistry.h"
#include "io/datasetio.h"
#include "visualization/fhhydrotools.h"

TEST(ToolReference, OutputsOnTheGridOfAnInputGetItsCoordinateSystem)
{
    FHTestInit();
    RegisterDefaultDataTypes();
    FHRegisterHydroTools();
    std::unique_ptr<GeoMapf> dem(FHTestValley(40,60,10.0,true));
    std::unique_ptr<GeoMapf> one(FHTestConstant(dem.get(),1.0f));
    ASSERT_FALSE(dem->projectionstring().empty());
    ToolContext ctx;
    ctx.add_to_catalog = false;
    ctx.args.Set("dem",std::any(dem.get()));
    ctx.args.Set("material",std::any(one.get()));
    const ToolInfo * t = GetToolRegistry().Find("AccufluxInf");
    ASSERT_NE(t,nullptr);
    ASSERT_TRUE(t->Run(ctx)) << ctx.error;
    ASSERT_EQ(ctx.Outputs().size(),1u);
    GeoMapf * q = ctx.Outputs()[0]->As<GeoMapf>();
    ASSERT_NE(q,nullptr);
    EXPECT_EQ(q->projectionstring(),dem->projectionstring());
    EXPECT_DOUBLE_EQ(q->west(),dem->west());
    EXPECT_DOUBLE_EQ(q->north(),dem->north());

    //(the rule itself: the same grid only, and never over a coordinate system the output has)
    const DataTypeInfo * map = DataTypeRegistry::Get().Find(std::type_index(typeid(GeoMapf)));
    ASSERT_TRUE(map != nullptr && map->inherit_reference);
    GeoMapf other(MaskedRaster<float>(20,20,dem->north(),dem->west(),10.0,-10.0),"","");
    EXPECT_FALSE(map->inherit_reference(&other,dem.get()));
    EXPECT_TRUE(other.projectionstring().empty());
}
