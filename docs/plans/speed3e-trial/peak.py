import resource,subprocess,sys
r=subprocess.run(sys.argv[1:],stderr=subprocess.DEVNULL); u=resource.getrusage(resource.RUSAGE_CHILDREN)
print(u.ru_maxrss,0,u.ru_minflt,file=sys.stderr); sys.exit(r.returncode)
