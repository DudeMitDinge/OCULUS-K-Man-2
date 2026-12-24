"""Assemble the same OCULUS assets and controls into a private Win32 resource."""
from pathlib import Path
import runpy
import sys

project = Path(__file__).resolve().parents[1]
output = Path(sys.argv[1]).resolve()
version = sys.argv[2]
parts = version.split(".")
assert len(parts) == 3 and all(p.isdigit() for p in parts)
fields = ",".join(parts) + ",0"
page = runpy.run_path(str(project / "Entwurf/build.py"))["content"]
page = page.replace("<h1>Editing shortcuts</h1>", f"<h1>Editing shortcuts</h1><span>K-Man 2 · {version}</span>")
native = (project / "source/plugin/Native.js").read_text(encoding="utf-8")
policy = """<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; font-src data:; base-uri 'none'; form-action 'none'">"""
page = page.replace('<meta charset="utf-8">', '<meta charset="utf-8">' + policy)
page = page.replace('</body>', '<script>\n' + native + '\n</script></body>')
html = output / "editor.html"
html.write_text(page, encoding="utf-8")
resources = f'''#pragma code_page(65001)
212 RCDATA "{html.as_posix()}"
1 VERSIONINFO
 FILEVERSION {fields}
 PRODUCTVERSION {fields}
 FILEOS 0x40004
 FILETYPE 0x2
BEGIN
 BLOCK "StringFileInfo"
 BEGIN
  BLOCK "040904b0"
  BEGIN
   VALUE "CompanyName", "OCULUS"
   VALUE "FileDescription", "OCULUS K-Man 2 VST3"
   VALUE "FileVersion", "{version}.0"
   VALUE "OriginalFilename", "OCULUSKMan2.vst3"
   VALUE "ProductName", "OCULUS K-Man 2"
   VALUE "ProductVersion", "{version}"
  END
 END
 BLOCK "VarFileInfo"
 BEGIN
  VALUE "Translation", 0x0409, 1200
 END
END
'''
(output / "editor.rc").write_text(resources, encoding="utf-8")
