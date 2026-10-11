# Requires an accessible Qt desktop, pdflatex and Pillow. Uses per-run dev assets/data.
import os, subprocess, time, sys, shutil, tempfile
from pathlib import Path
from PIL import Image
root=Path(__file__).resolve().parents[2]
folder=Path(tempfile.mkdtemp(prefix='gui-tests-',dir=root/'build/transparency'))
exe=folder/'sioyek-transparency-dev'
for name in ['sioyek-transparency-dev','prefs.config','keys.config','tutorial.pdf']:
 shutil.copy2(root/'build/transparency'/name,folder/name)
shutil.copytree(root/'pdf_viewer/shaders',folder/'shaders')
with (folder/'latex.log').open('w') as log:
 for name in ['unpainted','painted']:
  subprocess.run(['pdflatex','-interaction=nonstopmode','-halt-on-error',f'-output-directory={folder}',str(root/f'tests/transparency/{name}.tex')],cwd=folder,stdout=log,stderr=log,check=True)
env=os.environ.copy(); env['XDG_CONFIG_HOME']=str(folder/'config'); env['XDG_DATA_HOME']=str(folder/'data'); env.setdefault('QT_QPA_PLATFORM','wayland' if env.get('WAYLAND_DISPLAY') else 'xcb')
for name,pdf,transparent,commands in [
 ('disabled','unpainted',False,''),
 ('painted','painted',True,''),
 ('normal-final','unpainted',True,''),
 ('custom-final','unpainted',True,'toggle_custom_color;'),
 ('dark-final','unpainted',True,'toggle_dark_mode;'),
 ('margins','unpainted',True,'fit_to_page_height;zoom_out;'),
 ('translucent','unpainted',True,'setconfig_transparent_background_opacity(0.7);fit_to_page_height;zoom_out;'),
 ('sliced','unpainted',True,'setconfig_sliced_rendering(1);'),
 ('gamma','unpainted',True,'setconfig_gamma(0.7);')]:
 if len(sys.argv)>1 and name not in sys.argv[1:]: continue
 instance='transparency-verify-'+name
 base=[str(exe),'--instance-name',instance,'--no-auto-config']
 args=base+(['--transparent-pages'] if transparent else [])+[str(folder/(pdf+'.pdf'))]
 with (folder/('gui-'+name+'.log')).open('w') as log:
  p=subprocess.Popen(args,env=env,stdout=log,stderr=log)
  try:
   time.sleep(3)
   subprocess.run(base+['--execute-command',commands+'wait_for_renders_to_finish'],env=env,stdout=log,stderr=log,check=True,timeout=15)
   time.sleep(2)
   subprocess.run(base+['--execute-command',f'framebuffer_screenshot({folder}/{name}.png)'],env=env,stdout=log,stderr=log,check=True,timeout=15)
   time.sleep(1)
   im=Image.open(folder/(name+'.png')).convert('RGBA')
   hist=im.getchannel('A').histogram()
   print(name,im.size,'transparent=',hist[0],'opaque=',hist[255],flush=True)
   assert hist[255]>1000
   if name=='margins': assert im.getpixel((0,0))[3]==0
   if name=='translucent':
    assert 177 <= im.getpixel((0,0))[3] <= 180
    assert sum(hist[177:181])>1000
    assert hist[0]==0
   if not transparent: assert hist[0]==0
   elif pdf=='unpainted' and name!='translucent': assert hist[0]>1000
   elif name=='translucent': pass
   else: assert sum(1 for r,g,b,a in im.getdata() if r>200 and g>200 and b<40 and a==255)>1000
   subprocess.run(base+['--execute-command','quit'],env=env,stdout=log,stderr=log,check=True,timeout=15)
   p.wait(timeout=10)
  finally:
   if p.poll() is None: p.terminate(); p.wait(timeout=10)
assert (folder/'config/sioyek-transparent').is_dir()
assert (folder/'data/sioyek-transparent/local.db').is_file()
assert (folder/'data/sioyek-transparent/shared.db').is_file()
assert not (folder/'data/local.db').exists()
print(f'GUI alpha and XDG path checks passed. Artifacts: {folder}',flush=True)
