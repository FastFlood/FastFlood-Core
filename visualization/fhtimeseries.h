#ifndef FHTIMESERIES_H
#define FHTIMESERIES_H

/*
 * Series of values in scripts and tools (the methods are in algorithms/timeseries):
 *  - arrays and tables: ArgSort, Ranks, SortedUnique, Reorder; Table.SortBy (several columns, by name or number),
 *    Table.SortColumns (by the values of a row), Table.Transpose, Table.RowNumbers, Table.Interpolate,
 *    Table.CorrelationMatrix
 *  - values between points: Interpolate1D (linear, nearest, step, cubic, akima, pchip, kriging), MapValueBicubic,
 *    Kriging and Kriging1D (estimate and uncertainty), KrigingMaps, CoKrigingMaps (collocated, with a secondary map),
 *    VariogramFit
 *  - time series: TimeSeconds, TimeText, SeriesQualityFlags, SeriesClean, CrossCorrelation, AutoCorrelation,
 *    SeriesPeriod, SeriesForecast, SeriesSynthetic, RainfallGenerator
 *  - extremes: LMoments, AnnualMaxima, PeaksOverThreshold, POTReturnLevels (generalized Pareto and Poisson),
 *    MEVReturnLevels (the metastatistical extreme value distribution), ExtremeParameterMaps
 *  - rain and discharge: IDFFromSeries, ChicagoStorm, RunoffCN, UnitHydrograph, Hydrograph
 * The tools (fhtimeseriestools.cpp): Kriging, CoKriging, GridExtremes, ExtremeValues, SeriesQuality, SeriesForecast,
 * StochasticRainfall, IDFCurves, Hydrograph, CorrelationMatrix.
 */

#include <functional>

class asIScriptEngine;
struct asSFuncPtr;
using FHScriptReg = std::function<void(const char *, const asSFuncPtr &, const char *, const char *)>;

// the functions of scripts (after the type Table is registered)
void FHRegisterTimeSeriesScripting(asIScriptEngine * engine, const FHScriptReg & reg);
// the tools in the registry of tools
void FHRegisterTimeSeriesTools();

#endif // FHTIMESERIES_H
