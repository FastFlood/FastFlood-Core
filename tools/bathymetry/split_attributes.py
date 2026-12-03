import pickle,glob,os,sys
for f in sorted(glob.glob('cache/*.shp.pkl')):
    out='attr/'+os.path.basename(f)
    if os.path.exists(out): continue
    d=pickle.load(open(f,'rb'))
    for x in d.values(): del x['geom']
    pickle.dump(d,open(out+'.part','wb')); os.replace(out+'.part',out)
