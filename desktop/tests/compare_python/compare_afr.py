import json
cases=json.load(open('__WORK__/afr_cases.json')); cpp=json.load(open('__WORK__/cpp_afr.json')); bad=0
for i,(c,r) in enumerate(zip(cases,cpp)):
    py=c["py"]
    if c["t"]=="mutter": py={"p":py,"serial":c["serial"]}
    if c["t"]=="hypr": pass
    if py!=r:
        bad+=1
        if bad<=8: print("DIFF",i,c["t"],json.dumps(c)[:300]); print(" py ",json.dumps(py)[:500]); print(" c++",json.dumps(r)[:500])
print(len(cases),len(cpp),"diffs",bad)
