"""Схемы для записки: архитектура приложения и параллельная итерация k-means.
Пишет report/diagrams/*.html; PNG снимаются утилитой bin/snap."""
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "report" / "diagrams"
OUT.mkdir(parents=True, exist_ok=True)
CSS = "<style>body{margin:0;background:#fff;font-family:'Times New Roman',serif}text{font-size:17px}</style>"
DEFS = ("<defs><marker id='a' markerWidth='10' markerHeight='8' refX='9' refY='4' orient='auto'>"
        "<path d='M0,0 L10,4 L0,8 z' fill='#333'/></marker></defs>")
BLUE, YELLOW, GREEN = "#e8f0fe", "#fff8e1", "#f1f8e9"


def box(x, y, w, h, lines, fill="#fff"):
    s = f"<rect x='{x}' y='{y}' width='{w}' height='{h}' rx='6' fill='{fill}' stroke='#333' stroke-width='1.3'/>"
    n = len(lines)
    for i, line in enumerate(lines):
        yy = y + h / 2 + (i - (n - 1) / 2) * 20 + 6
        s += f"<text x='{x + w / 2}' y='{yy}' text-anchor='middle'>{line}</text>"
    return s


def arr(x1, y1, x2, y2):
    return (f"<line x1='{x1}' y1='{y1}' x2='{x2}' y2='{y2}' stroke='#333' stroke-width='1.3' "
            "marker-end='url(#a)'/>")


def save(name, w, h, body):
    svg = f"<svg xmlns='http://www.w3.org/2000/svg' width='{w}' height='{h}'>{DEFS}{body}</svg>"
    (OUT / name).write_text(f"<html><head><meta charset='utf-8'>{CSS}</head><body>{svg}</body></html>",
                            encoding="utf-8")


# Архитектура приложения
s = box(20, 20, 220, 70, ["Файлы Binance", "SYMBOL-1h-ГГГГ-ММ.csv"])
s += box(20, 200, 220, 90, ["main.cpp", "меню, команды run,", "elbow, bench, report"], YELLOW)
s += box(300, 20, 200, 70, ["candles.cpp", "загрузка OHLCV"])
s += box(560, 20, 200, 70, ["features.cpp", "признаки, z-оценка"], BLUE)
s += box(560, 200, 200, 70, ["kmeans.cpp", "k-means++, Ллойд, силуэт"], BLUE)
s += box(300, 200, 200, 70, ["report.cpp", "режимы, HTML, CSV"])
s += box(800, 110, 160, 90, ["common.hpp", "run_blocks,", "блоки, таймер"], BLUE)
s += box(300, 370, 200, 70, ["Консоль", "таблицы, время"], GREEN)
s += box(560, 370, 200, 70, ["HTML-отчёт", "графики SVG"], GREEN)
s += box(20, 370, 220, 70, ["CSV меток", "режим каждой точки"], GREEN)
s += arr(240, 55, 300, 55) + arr(500, 55, 560, 55) + arr(660, 90, 660, 200) + arr(560, 235, 500, 235)
s += arr(240, 245, 300, 245) + arr(240, 210, 330, 90)
s += arr(400, 270, 400, 370) + arr(500, 265, 560, 385) + arr(300, 265, 240, 385)
s += arr(800, 155, 760, 75) + arr(800, 170, 760, 225)
s += f"<rect x='800' y='300' width='14' height='14' fill='{BLUE}' stroke='#333'/>"
s += "<text x='820' y='312' font-size='15'>модули с OpenMP</text>"
save("arch.html", 980, 460, s)

# Параллельная итерация k-means
s = box(330, 10, 320, 60, ["Главный поток", "центроиды C (k × 5)"], YELLOW)
s += "<text x='665' y='35' font-size='15'>fork: #pragma omp parallel for</text>"
s += "<text x='665' y='55' font-size='15'>schedule(runtime)</text>"
cols = [(60, "Поток 0", "блоки 0, 1, …"), (290, "Поток 1", "блоки …"),
        (520, "…", "…"), (750, "Поток T−1", "блоки …, 511")]
for x, nm, bl in cols:
    s += arr(490, 70, x + 90, 130)
    s += box(x, 130, 180, 140, [nm, bl, "ближайший центроид,", "частичные суммы", "bsum[b], bcnt[b]"], BLUE)
    s += arr(x + 90, 270, 490, 340)
s += "<text x='640' y='318' font-size='15'>join: неявный барьер</text>"
s += box(270, 340, 440, 80, ["Главный поток", "сложение 512 блоков в порядке номеров,",
                             "новые центроиды = сумма / количество"], YELLOW)
s += arr(490, 420, 490, 460)
s += box(320, 460, 340, 60, ["Сдвиг центроидов ≤ tol?", "да – конец, нет – следующая итерация"])
s += ("<path d='M320,490 L25,490 L25,40 L330,40' fill='none' stroke='#333' stroke-width='1.3' "
      "stroke-dasharray='6,4' marker-end='url(#a)'/>")
s += "<text x='18' y='280' font-size='15' transform='rotate(-90 18 280)'>нет</text>"
save("iter.html", 980, 530, s)
print("схемы записаны в", OUT)
