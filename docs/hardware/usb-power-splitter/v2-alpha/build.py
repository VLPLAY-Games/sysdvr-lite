"""Prototype fit enclosure. Requires numpy,trimesh,manifold3d,Pillow. mm."""
from pathlib import Path
import json, zipfile, xml.etree.ElementTree as ET
import numpy as np
import trimesh as tm
P=Path(__file__).resolve().parent
W,D,H=69.,44.,20.4
def box(size,pos):
 m=tm.creation.box(extents=size);m.apply_translation(pos);return m
def cyl(r,h,pos):
 m=tm.creation.cylinder(radius=r,height=h,sections=48);m.apply_translation(pos);return m
def union(ms):return tm.boolean.union(ms,engine='manifold')
def sub(a,bs):return tm.boolean.difference([a,*bs],engine='manifold')
def wedge(x0,x1,z0,z1,y0,y1):
 # Triangular buttress, slope abs(dx/dz)=1, extruded along Y.
 v=[[x0,y0,z1],[x1,y0,z0],[x1,y0,z1],[x0,y1,z1],[x1,y1,z0],[x1,y1,z1]]
 f=[[0,2,1],[3,4,5],[0,1,4],[0,4,3],[1,2,5],[1,5,4],[2,0,3],[2,3,5]]
 m=tm.Trimesh(v,f);m.fix_normals(multibody=False);return m
def rounded_port(w,h,depth,pos,r=1.2,axis='y'):
 # Rounded rectangle extruded through a side wall. All dimensions mm.
 shapes=[box([w-2*r,depth,h],(0,0,0)),box([w,depth,h-2*r],(0,0,0))]
 for x in [-w/2+r,w/2-r]:
  for z in [-h/2+r,h/2-r]:
   c=cyl(r,depth,(0,0,0));c.apply_transform(tm.transformations.rotation_matrix(np.pi/2,[1,0,0]));c.apply_translation([x,0,z]);shapes.append(c)
 m=union(shapes)
 if axis=='x':m.apply_transform(tm.transformations.rotation_matrix(np.pi/2,[0,0,1]))
 m.apply_translation(pos);return m
def soft_box(w,d,h,r=4.0,e=.35,z0=0):
 # Rounded XY corners plus a small circular fillet at upper/lower perimeter.
 layers=[(0.,e)]
 if e:
  for t in np.linspace(0,np.pi/2,7)[1:]:layers.append((e*(1-np.cos(t)),e*(1-np.sin(t))))
 else:layers=[(0.,0.)]
 layers += [(h-z,delta) for z,delta in reversed(layers)]
 vs=[]
 for z,delta in layers:
  rr=r-delta
  for cx,cy,start in [(w/2-r,d/2-r,0),(-w/2+r,d/2-r,90),(-w/2+r,-d/2+r,180),(w/2-r,-d/2+r,270)]:
   for deg in np.linspace(start,start+90,17):
    a=np.deg2rad(deg);vs.append([cx+rr*np.cos(a),cy+rr*np.sin(a),z0+z])
 n=68;fs=[]
 for k in range(len(layers)-1):
  for j in range(n):
   a=k*n+j;b=k*n+(j+1)%n;c=(k+1)*n+(j+1)%n;dd=(k+1)*n+j;fs.extend([[a,b,c],[a,c,dd]])
 for j in range(1,n-1):fs.append([0,j+1,j]);off=(len(layers)-1)*n;fs.append([off,off+j,off+j+1])
 m=tm.Trimesh(vs,fs);m.fix_normals(multibody=False);return m
wall=1.6
base=sub(soft_box(W,D,H),[soft_box(W-2*wall,D-2*wall,H+2,r=2.4,e=0,z0=wall)])
# PCB supported at z11.4 by small wall-connected shelves, not full-height pillars.
opi=[(x,y) for x in [-29,29] for y in [-11.5,11.5]]
features=[]
for x,y in opi:
 features += [box([6.8,5.4,1.6],(np.sign(x)*31,y,10.6)),cyl(2.7,1.6,(x,y,10.6)),cyl(1.15,2.3,(x,y,12.55)),wedge(np.sign(x)*26.3,np.sign(x)*33.1,3.0,9.8,y-2.7,y+2.7)]
# Lower splitter supports: 23 mm nominal hole pitch; pegs are provisional.
for x in [-26.2,-3.2]:
 features += [cyl(2.7,3.0,(x,-16.5,3.1)),cyl(1.1,4.0,(x,-16.5,6.6))]
# Red board hole positions estimated from orthographic supplier image.
# 16.8 mm pitch, 2.3 mm inset from connector-side edge; fit prototype only.
red_holes=[(10.2,16.9),(27.0,16.9)]
features += [box([23.2,16.8,2.9],(18.6,13.6,2.95))]
for x,y in red_holes:features += [cyl(1.2,2.5,(x,y,5.65))]
base=union([base,*features])
base=sub(base,[rounded_port(10.4,5.6,6,(18.6,22,7.0),1.5),rounded_port(13.4,6.2,6,(20.175,22,13.8),1.2),rounded_port(11.5,7,7,(-14.7,-22,7.5),1.5),rounded_port(17,4.8,6,(-34.5,0,11.9),1.0,axis='x')])
# Friction cap; bosses hold board down onto support shelves, no board screws.
lid=soft_box(W,D,1.6)
rim=sub(soft_box(65.4,40.4,2,r=2.2,e=0,z0=-2),[soft_box(63,38,4,r=1.0,e=0,z0=-3)])
press=[]
for x,y in opi:
 press.append(sub(cyl(2.7,7.7,(x,y,-3.85)),[cyl(1.4,10,(x,y,-4))]))
# Antenna clips derived from the original user-supplied case.
clips=[tm.load(P/'assets'/'antenna-clips.stl')]
# Removable split retaining caps instead of tall lid posts: antenna path stays clear.
split_caps=[]
for x in [-26.2,-3.2]:
 cap=sub(cyl(2.6,2.2,(x,-16.5,7.45)),[cyl(1.05,4,(x,-16.5,7.45)),box([.7,4,4],(x,-14.5,7.45))])
 split_caps.append(cap)
red_press=[]
red_contact_z=6.15
for x,y in red_holes:
 h=H-red_contact_z+.2
 pillar=cyl(2.6,h,(x,y,red_contact_z-H+h/2))
 pillar=sub(pillar,[box([8,8,40],(x,11.6,-8)),cyl(1.5,2.2,(x,y,6.7-H))])
 red_press.append(pillar)
lid=union([lid,rim,*press,*clips,*red_press])
lid=sub(lid,[box([3,24,5],(x,0,0)) for x in np.arange(-21,22,6)])
meshes={'base':base,'lid':lid,'splitter-cap-1':split_caps[0],'splitter-cap-2':split_caps[1]}
# Flat print layouts, no printer profiles; three separate objects.
layouts={};report={}
for name,m in meshes.items():
 m.remove_unreferenced_vertices();assert m.is_watertight and m.is_winding_consistent and m.volume>0,(name,'bad mesh')
 assert len(m.split())==1,(name,'disconnected solid')
 q=m.copy()
 if name=='lid':q.apply_transform(tm.transformations.rotation_matrix(np.pi,[1,0,0]))
 q.apply_translation([0,0,-q.bounds[0,2]])
 q.export(P/(name+'.stl'))
 offset={'base':(46,34),'lid':(46,105),'splitter-cap-1':(125,35),'splitter-cap-2':(110,45)}[name]
 q.apply_translation([*offset,0]);layouts[name]=q
 report[name]={'watertight':bool(m.is_watertight),'components':len(m.split()),'triangles':len(m.faces),'bounds_mm':m.bounds.tolist(),'volume_mm3':float(m.volume)}
proxies={'opi':box([65,30,1.2],(0,0,12.0)),
         'splitter':box([30,25,1.6],(-14.7,-6.5,5.4)),
         'power':box([21.6,12.8,1.6],(18.6,12.8,5.2))}
# Clear holes in proxy PCBs for locating pegs.
proxies['opi']=sub(proxies['opi'],[cyl(1.375,5,(x,y,12.0)) for x,y in opi])
proxies['power']=sub(proxies['power'],[cyl(1.65,5,(x,y,5.2)) for x,y in red_holes])
proxies['splitter']=sub(proxies['splitter'],[cyl(1.375,5,(x,-16.5,5.4)) for x in [-26.2,-3.2]])
for name,m in proxies.items():
 overlap=tm.boolean.intersection([base,m],engine='manifold')
 vol=overlap.volume if len(overlap.faces) else 0
 assert abs(vol)<.01,(name,'PCB hits case',vol)
assembly_lid=lid.copy();assembly_lid.apply_translation([0,0,H])
overlap=tm.boolean.intersection([base,assembly_lid],engine='manifold')
assert not len(overlap.faces) or abs(overlap.volume)<.01
for name,m in proxies.items():
 overlap=tm.boolean.intersection([assembly_lid,m],engine='manifold')
 assert not len(overlap.faces) or abs(overlap.volume)<.01,('lid hits',name,overlap.volume)
assert abs(H+1.6-22)<1e-6
report['red_board_mount']={'source':'supplier orthographic image scaled by 21.6 x 12.8 mm outline','pitch_mm':16.8,'connector_edge_inset_mm':2.3,'hole_diameter_estimate_mm':[3.3,3.5],'pitch_uncertainty_estimate_mm':.3,'peg_diameter_mm':2.4,'contact_z_mm':6.15,'pcb_top_z_mm':6.0,'physical_verification':False}
# Check the continuous antenna envelope AND a straight insertion corridor.
antenna=cyl(2.6,48,(0,0,0))
antenna.apply_transform(tm.transformations.rotation_matrix(np.pi/2,[0,1,0]))
antenna.apply_translation([.5,-16.1,H-3.5])
insertion=box([48,5.2,7.5],(.5,-16.1,H-3.5-3.75))
for m in [base,*split_caps]:
 for env in [antenna,insertion]:
  q=tm.boolean.intersection([m,env],engine='manifold')
  assert not len(q.faces) or abs(q.volume)<.01,('antenna/cap conflict',q.volume)
for cap in split_caps:
 for name,m in proxies.items():
  q=tm.boolean.intersection([cap,m],engine='manifold')
  assert not len(q.faces) or abs(q.volume)<.01,('cap/PCB conflict',name,q.volume)
report['splitter_hold_down']={'type':'two removable split push-fit caps','lid_posts_removed':True,'cap_outer_diameter_mm':5.2,'nominal_bore_mm':2.1,'peg_diameter_mm':2.2,'cap_height_mm':2.2,'cap_bottom_z_mm':6.35,'cap_top_z_mm':8.55,'slot_width_mm':.7,'physical_fit_verified':False}
report['antenna_clearance']={'seat_envelope_diameter_mm':5.2,'checked_span_mm':48,'seat_center_mm':[.5,-16.1,H-3.5],'insertion_depth_mm':7.5,'note':'nominal envelope inferred from original clips, actual antenna/cable dimensions unknown','base_and_caps_clear':True}
report['nominal_fit_checks']='PCB envelopes with holes clear plastic; cap clears base; actual parts need fit test'
# Standard 3MF model archive, mm units; no inherited printer/gcode settings.
ns='http://schemas.microsoft.com/3dmanufacturing/core/2015/02';ET.register_namespace('',ns)
root=ET.Element('{'+ns+'}model',{'unit':'millimeter','xml:lang':'en-US'});ET.SubElement(root,'{'+ns+'}metadata',{'name':'Title'}).text='Orange Pi USB power dock v2-alpha - FIT PROTOTYPE'
res=ET.SubElement(root,'{'+ns+'}resources');build=ET.SubElement(root,'{'+ns+'}build')
for idx,(name,m) in enumerate(layouts.items(),1):
 o=ET.SubElement(res,'{'+ns+'}object',{'id':str(idx),'type':'model','name':name});mesh=ET.SubElement(o,'{'+ns+'}mesh');vs=ET.SubElement(mesh,'{'+ns+'}vertices');ts=ET.SubElement(mesh,'{'+ns+'}triangles')
 for v in m.vertices:ET.SubElement(vs,'{'+ns+'}vertex',dict(zip(['x','y','z'],[f'{a:.7f}' for a in v])))
 for f in m.faces:ET.SubElement(ts,'{'+ns+'}triangle',dict(zip(['v1','v2','v3'],map(str,f))))
 ET.SubElement(build,'{'+ns+'}item',{'objectid':str(idx)})
with zipfile.ZipFile(P/'OrangePi-power-dock-v2-alpha.3mf','w',zipfile.ZIP_DEFLATED) as z:
 z.writestr('3D/3dmodel.model',ET.tostring(root,encoding='utf-8',xml_declaration=True))
 z.writestr('[Content_Types].xml','<?xml version="1.0"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>')
 z.writestr('_rels/.rels','<?xml version="1.0"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
report['port_reference']={'source':'user original 3MF cutouts, not factory dimension drawing','usb_centres_x_mm':[-21.55,-8.94],'hdmi_centre_x_mm':20.175,'usb_pitch_mm':12.61,'usb2_to_hdmi_mm':29.115,'plug_envelope_mm':[14.3,9.4]}
(P/'validation.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
