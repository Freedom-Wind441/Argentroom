# SPDX-License-Identifier: GPL-3.0-only
import os,sys,time,subprocess
outfile,cmd=sys.argv[1],sys.argv[2:]
t=time.monotonic();p=subprocess.Popen(cmd)
_,status,ru=os.wait4(p.pid,0)
ret=os.waitstatus_to_exitcode(status)
p.returncode=ret
with open(outfile,'w') as f:f.write(f'peak_kib={ru.ru_maxrss} wall_s={time.monotonic()-t:.6f} code={ret}\n')
sys.exit(ret if ret>=0 else 128-ret)
