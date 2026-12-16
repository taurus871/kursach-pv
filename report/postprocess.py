"""Доводка собранного kursach.docx, которую не делает build.py:
- разрыв страницы перед РЕФЕРАТОМ (иначе он попадает на титульный лист);
- «ПРИЛОЖЕНИЕ А» и название приложения – на разных строках, название обычным регистром;
- число страниц и приложений в реферате.
Запуск: python postprocess.py kursach.docx          – структура (до обновления содержания)
       python postprocess.py kursach.docx --pages  – число страниц (после обновления содержания)"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import docx
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_TAB_ALIGNMENT
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm

APPENDIX_TITLES = {"А": "Инструкция по запуску", "Б": "Основные фрагменты исходного кода"}

path = Path(sys.argv[1])
PAGES_ONLY = "--pages" in sys.argv
d = docx.Document(str(path))


def structure():
    global d
    def set_page_break_before(p):
        p.paragraph_format.page_break_before = True  # python-docx соблюдает порядок элементов pPr


    appendices = 0
    for p in d.paragraphs:
        t = p.text.strip()
        if t == "РЕФЕРАТ":
            set_page_break_before(p)
        m = re.match(r"^ПРИЛОЖЕНИЕ ([А-Я])\s+\S", t)
        if m and m.group(1) in APPENDIX_TITLES:
            appendices += 1
            runs = p.runs
            runs[0].text = f"ПРИЛОЖЕНИЕ {m.group(1)}"
            for r in runs[1:]:
                r.text = ""
            runs[0].add_break()
            runs[0].add_text(APPENDIX_TITLES[m.group(1)])


    def replace_in_paragraphs(old, new):
        for p in d.paragraphs:
            if old in p.text:
                for r in p.runs:
                    if old in r.text:
                        r.text = r.text.replace(old, new)


    replace_in_paragraphs("0 прил.", f"{appendices} прил.")

    # Формулы: номер «(N)» выносится из формулы к правому полю.
    # Формула ставится по центральной табуляции (8,25 см), номер – по правой (16,5 см).
    M = "http://schemas.openxmlformats.org/officeDocument/2006/math"
    formulas = 0
    for p in d.paragraphs:
        para = p._p.find(f"{{{M}}}oMathPara")
        if para is None:
            continue
        om = para.find(f"{{{M}}}oMath")
        runs = [c for c in om if c.tag == f"{{{M}}}r"]
        tail = ""
        taken = []
        for r in reversed(list(om)):
            if r.tag != f"{{{M}}}r":
                break
            tail = "".join(t.text or "" for t in r.iter(f"{{{M}}}t")) + tail
            taken.append(r)
            if re.fullmatch(r"\s*\(\d+\)", tail):
                break
        m = re.fullmatch(r"\s*\((\d+)\)", tail)
        if not m:
            continue
        for r in taken:
            om.remove(r)
        while len(om) and om[-1].tag == f"{{{M}}}r" and not "".join(
                t.text or "" for t in om[-1].iter(f"{{{M}}}t")).strip():
            om.remove(om[-1])  # пробелы между формулой и номером
        para.addprevious(om)
        p._p.remove(para)
        pf = p.paragraph_format
        pf.tab_stops.clear_all()
        pf.tab_stops.add_tab_stop(Cm(8.25), WD_TAB_ALIGNMENT.CENTER)
        pf.tab_stops.add_tab_stop(Cm(16.5), WD_TAB_ALIGNMENT.RIGHT)
        pf.left_indent = Cm(0)
        pf.first_line_indent = Cm(0)
        pf.alignment = WD_ALIGN_PARAGRAPH.LEFT
        before = OxmlElement("w:r")
        before.append(OxmlElement("w:tab"))
        om.addprevious(before)
        after = OxmlElement("w:r")
        after.append(OxmlElement("w:tab"))
        num = OxmlElement("w:t")
        num.text = f"({m.group(1)})"
        after.append(num)
        om.addnext(after)
        formulas += 1
    print(f"формул с номером справа: {formulas}")
    d.save(str(path))



if not PAGES_ONLY:
    structure()
    sys.exit(0)

# Число страниц: конвертация в PDF через LibreOffice и подсчёт страниц.
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(["soffice", "--headless", "--convert-to", "pdf", "--outdir", tmp, str(path)],
                   check=True, capture_output=True)
    info = subprocess.run(["pdfinfo", str(Path(tmp) / (path.stem + ".pdf"))],
                          check=True, capture_output=True, text=True).stdout
    pages = int(re.search(r"Pages:\s+(\d+)", info).group(1))

d = docx.Document(str(path))
for p in d.paragraphs:
    if "{{PAGES}}" in p.text:
        # плейсхолдер может быть разбит на несколько runs
        full = p.text.replace("{{PAGES}}", str(pages))
        for r in p.runs[1:]:
            r.text = ""
        p.runs[0].text = full
d.save(str(path))
print(f"готово: страниц {pages}")
