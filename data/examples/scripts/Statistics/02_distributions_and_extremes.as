// Statistics of a table and extreme values: summary statistics, a trend, L-moments, five distributions fitted to the
// annual maximum discharge and compared (Kolmogorov-Smirnov), return levels with 90 % confidence bounds, and charts
//
// The data is data/examples/data/annual_maxima.csv (year, discharge in m3/s); use a CSV of your own with a column of
// yearly maxima the same way.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

// (distributions for yearly maxima; DistFit also has normal, exponential, gamma, weibull and gpd)
// the largest distance between the fitted and the observed distribution (Kolmogorov-Smirnov): smaller fits better
double KS(const string &in dist, const array<double> &in p, array<double> sorted)
{
    sorted.SortAsc();
    double d = 0.0;
    double n = sorted.length();
    for(uint i = 0; i < sorted.length(); i++)
    {
        double f = DistCdf(dist, p, sorted[i]);
        d = max(d, max(abs(f - i / n), abs(f - (i + 1) / n)));
    }
    return d;
}

void main()
{
    // 1. the table and its statistics
    Table@ t = LoadTable(D("annual_maxima.csv"));
    Print(t.Describe().ToText());
    Print("Mean " + t.Stat("discharge_m3s", "mean") + " m3/s, 90th percentile " + t.Stat("discharge_m3s", "p90") + " m3/s");
    Print("Trend: correlation of the discharge with the year " + t.Correlation("year", "discharge_m3s"));
    array<double>@ q = t.Column("discharge_m3s");

    // 2. the shape of the values: L-moments (mean, scale, L-skewness, L-kurtosis)
    array<double>@ lm = LMoments(q);
    Print("L-moments: l1 " + lm[0] + ", l2 " + lm[1] + ", t3 " + lm[2] + ", t4 " + lm[3]);

    // 3. five distributions fitted and compared
    array<string> dists = {"gumbel", "gev", "lognormal", "pearson3", "logpearson3"};
    string best;
    double best_ks = 1e9;
    for(uint i = 0; i < dists.length(); i++)
    {
        array<double>@ p = DistFit(dists[i], q);
        double ks = KS(dists[i], p, q);
        Print(dists[i] + ": KS distance " + ks);
        if(ks < best_ks) { best_ks = ks; best = dists[i]; }
    }
    Print("Best fit: " + best);

    // 4. return levels of the best and of Gumbel, with confidence bounds of the best (bootstrap)
    array<double> periods = {2, 5, 10, 25, 50, 100, 250, 500};
    array<double>@ lb = DistReturnLevels(best, q, periods);
    array<double>@ lg = DistReturnLevels("gumbel", q, periods);
    array<double>@ bounds = DistReturnLevelBounds(best, q, periods, 0.9, 500);
    string csv = "return period (years)," + best + ",lower 90 %,upper 90 %,gumbel\n";
    for(uint i = 0; i < periods.length(); i++)
    {
        csv += periods[i] + "," + lb[i] + "," + bounds[i] + "," + bounds[i + periods.length()] + "," + lg[i] + "\n";
        Print("T = " + periods[i] + " years: " + lb[i] + " m3/s (" + bounds[i] + " to " + bounds[i + periods.length()] + ")");
    }
    Print("The largest flood on record (" + t.Stat("discharge_m3s", "max") + " m3/s) has a return period of " +
          DistReturnPeriod(best, q, t.Stat("discharge_m3s", "max")) + " years");

    // 5. charts: the return levels, and the series over the years
    ChartShow("Return levels", csv, "logx;xlabel=return period (years);ylabel=discharge (m3/s)");
    ChartSave("Return levels", O("return_levels.png"));
    string series = "year,discharge (m3/s)\n";
    for(int r = 0; r < t.Rows(); r++) series += t.Get(r, "year") + "," + t.Number(r, "discharge_m3s") + "\n";
    ChartShow("Annual maxima", series, "bars;xlabel=year;ylabel=discharge (m3/s)");
    ShowHistogram(q, "Annual maxima (histogram)", 10, "discharge (m3/s)");

    // 6. the table with the return levels, saved as CSV
    Table@ levels = Table();
    levels.AddColumn("period_years", periods);
    levels.AddColumn("level_m3s", lb);
    SaveTable(levels, O("return_levels.csv"));
}
