@echo off
rem Where the slopes failed
rem Do the slopes that failed in the hurricane come out as the weak ones?
rem The simulations of the validation case multihazard/01_where_slopes_fail: results/multihazard/README.md
if not exist out mkdir out

fhscript run.as
