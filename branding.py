from pathlib import Path
import re, shutil, sys, xml.etree.ElementTree as ET
prefix=Path(sys.argv[1])
root=Path(__file__).resolve().parent
final=(prefix/'share/applications/org.kde.kalgebra.Local.desktop').exists()
app_id='org.kde.kalgebra.Local' if final else 'org.kde.kalgebra'
desktop=prefix/'share/applications'/f'{app_id}.desktop'
s=re.sub(r'^Name(?:\[[^\]]+\])?=.*$',lambda m:m.group(0).split('=')[0]+'=KAlgebra+',desktop.read_text(),flags=re.M)
tmp=desktop.with_suffix('.tmp');tmp.write_text(s);tmp.chmod(0o755);tmp.replace(desktop)
meta=prefix/'share/metainfo'/('org.kde.kalgebra.Local.metainfo.xml' if final else 'org.kde.kalgebra.appdata.xml')
tree=ET.parse(meta)
for e in tree.getroot().findall('name'):e.text='KAlgebra+'
tmp=meta.with_suffix('.tmp');tree.write(tmp,encoding='utf-8',xml_declaration=True);tmp.replace(meta)
for p in (prefix/'share/icons/hicolor').glob('*/apps/*'):
 if p.name.startswith(('kalgebra.','org.kde.kalgebra.Local.')):p.unlink()
target=prefix/'share/icons/hicolor/scalable/apps'/('org.kde.kalgebra.Local.svg' if final else 'kalgebra.svg')
target.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(root/'kalgebra-plus.svg',target)
