@echo off
rem Where the debris went
rem From the scars that were mapped, does the debris flow to the right places?
rem The simulations of the validation case multihazard/02_where_debris_went: results/multihazard/README.md
if not exist out mkdir out

fhscript run.as
