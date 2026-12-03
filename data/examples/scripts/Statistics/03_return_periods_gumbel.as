// Extreme value statistics: a Gumbel distribution fitted to 30 annual maxima of discharge, the discharge of return
// periods, and a chart (data/examples/data/annual_maxima.csv)
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    array<double> am = {45.2,63.4,37.8,45.1,39.3,58.6,33.2,31.0,44.5,50.8,56.9,47.5,55.7,41.0,27.0,31.5,27.4,39.0,44.2,39.8,46.5,43.8,51.0,50.6,38.6,39.5,47.4,47.8,38.5,39.0};
    array<double>@ fit = StatGumbelFit(am);
    Print("Gumbel: location " + fit[0] + ", scale " + fit[1]);

    array<double> rp = {2,5,10,25,50,100,250,1000};
    array<double>@ q = StatReturnLevels(am,rp);
    string csv = "return period (years),discharge (m3/s)\n";
    for(uint i = 0; i < rp.length(); i++)
    {
        Print("T = " + rp[i] + " years: " + q[i] + " m3/s");
        csv += rp[i] + "," + q[i] + "\n";
    }
    ChartShow("Return periods",csv,"logx;xlabel=return period (years);ylabel=discharge (m3/s)");
    ChartSave("Return periods",O("09_return_periods.png"));
}
