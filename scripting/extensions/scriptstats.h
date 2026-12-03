#ifndef SCRIPTSTATS_H
#define SCRIPTSTATS_H

/*
 * Statistics and linear algebra in scripts
 *  - statistics of arrays of numbers and of maps (the cells with a value): mean, spread, percentiles, histograms,
 *    correlation (Pearson, Spearman, Kendall), fits (linear, polynomial), tests (t-test, Mann-Whitney, normality) and
 *    extreme values (Gumbel fit, return levels)
 *  - Matrix: a matrix of numbers (Eigen) with the operators, inverse, determinant, solving, eigenvalues and singular
 *    values, from and to arrays and maps
 * The tests use the statistics tool box (external/stats, https://github.com/gerbenvoshol/Statistics-Tool-Box); ranks,
 * percentiles and fits are computed here (sorting, Eigen) so they stay quick for maps with millions of cells.
 */

#include <string>
#include <vector>

class asIScriptEngine;

struct FHScriptStatsDoc
{
    std::string decl;
    std::string category;
    std::string description;
};

// registers the functions and the Matrix type (after Map and array)
void RegisterScriptStats(asIScriptEngine * engine);

// the descriptions of the functions (for the reference of the editor)
const std::vector<FHScriptStatsDoc> & ScriptStatsDocs();
// adds a description (other parts of the scripting library that are documented with these, such as Field3D)
void ScriptStatsAddDoc(const FHScriptStatsDoc & d);

#endif // SCRIPTSTATS_H
