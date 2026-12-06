"""Generate the TimoxVasio SC FX use-case diagrams (SVG sources, then PNG at 2x).

    python3 docs/diagrams/usage_cases.py            # writes docs/diagrams/cas-*.svg
    python3 docs/diagrams/usage_cases.py --png      # also renders docs/images/schema-cas-*.png (Playwright + Chrome)
"""
import pathlib
import sys
from html import escape

ROOT = pathlib.Path(__file__).resolve().parent
TRACK = ("#f2f2f2", "#888", "#222")        # the Renoise track
PORT = ("#fff8e1", "#b08a1e", "#7a5e0e")   # a TimoxVasio port (another application, the sound card)
SC = ("#e6f4f1", "#2a8c78", "#1d5f52")     # the SuperCollider function in the plug-in

CASES = [
    ("cas-1-comme-direct", "1. Comme Direct", ("Piste Renoise", "", TRACK), ("Piste Renoise", "", TRACK),
     "IN = Piste, OUT = Piste. La fonction traite la piste, le résultat reste sur la piste.", False),
    ("cas-2-traiter-un-autre-logiciel", "2. Traiter le son d’un autre logiciel sur une piste",
     ("Ableton", "sortie, via TimoxVasio", PORT), ("Piste Renoise", "", TRACK),
     "IN = port d’Ableton, OUT = Piste. Le son d’Ableton est traité et arrive sur la piste Renoise.", False),
    ("cas-3-envoyer-vers-un-autre-logiciel", "3. Envoyer la piste traitée vers un autre logiciel",
     ("Piste Renoise", "", TRACK), ("Reaper", "entrée, via TimoxVasio", PORT),
     "IN = Piste, OUT = port de Reaper. La piste est traitée et envoyée à Reaper ; elle devient muette dans Renoise.", False),
    ("cas-4-piste-de-routage", "4. Piste de routage entre deux logiciels",
     ("Ableton", "sortie, via TimoxVasio", PORT), ("Reaper", "entrée, via TimoxVasio", PORT),
     "IN = port d’Ableton, OUT = port de Reaper. La piste Renoise est muette : elle ne sert qu’à porter la fonction.", False),
    ("cas-5-mesurer-la-latence", "5. Mesurer la latence d’un aller-retour",
     ("Reaper", "sortie, via TimoxVasio", PORT), ("Reaper", "entrée, via TimoxVasio", PORT),
     "OUT vers Reaper, IN depuis la sortie de Reaper. « Mesurer la latence » envoie un signal de test sur OUT et le date sur IN.", True),
]


def box(x, y, w, h, title, subtitle, colors, bold=True):
    fill, stroke, ink = colors
    parts = [f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="{fill}" stroke="{stroke}" stroke-width="2"/>']
    cy = y + h / 2 + (0 if subtitle else 6)
    weight = ' font-weight="600"' if bold else ""
    parts.append(f'<text x="{x + w / 2}" y="{cy - (4 if subtitle else 0)}" font-size="16"{weight} text-anchor="middle" fill="{ink}">{escape(title)}</text>')
    if subtitle:
        parts.append(f'<text x="{x + w / 2}" y="{cy + 18}" font-size="12.5" text-anchor="middle" fill="{ink}">{escape(subtitle)}</text>')
    return "\n  ".join(parts)


def svg(title, source, destination, caption, loop):
    height = 250 if loop else 200
    arrow = '<line x1="{}" y1="{}" x2="{}" y2="{}" stroke="#333" stroke-width="2" marker-end="url(#a)"/>'
    body = [
        f'<rect width="900" height="{height}" fill="#fff"/>',
        f'<text x="30" y="34" font-size="19" font-weight="600" fill="#222">{escape(title)}</text>',
        '<text x="125" y="62" font-size="12" text-anchor="middle" fill="#666">IN</text>',
        '<text x="775" y="62" font-size="12" text-anchor="middle" fill="#666">OUT</text>',
        box(30, 70, 190, 70, *source),
        box(290, 64, 320, 82, "TimoxVasio SC FX", "fonction SuperCollider", SC),
        box(680, 70, 190, 70, *destination),
        arrow.format(220, 105, 288, 105),
        arrow.format(610, 105, 678, 105),
    ]
    if loop:
        body.append('<path d="M 775 140 L 775 190 L 125 190 L 125 142" fill="none" stroke="#b08a1e" stroke-width="2" '
                    'stroke-dasharray="6 4" marker-end="url(#a)"/>')
        body.append('<text x="450" y="182" font-size="12.5" text-anchor="middle" fill="#7a5e0e">'
                    'le signal traverse Reaper et revient</text>')
    body.append(f'<text x="30" y="{height - 22}" font-size="14" fill="#555">{escape(caption)}</text>')
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="900" height="{height}" viewBox="0 0 900 {height}" '
            'font-family="Segoe UI, Arial, Helvetica, sans-serif">\n  <defs>\n    <marker id="a" viewBox="0 0 10 10" '
            'refX="9" refY="5" markerWidth="8" markerHeight="8" orient="auto"><path d="M0,0 L10,5 L0,10 z" fill="#333"/>'
            '</marker>\n  </defs>\n  ' + "\n  ".join(body) + "\n</svg>\n"), height


def main():
    sizes = {}
    for name, title, source, destination, caption, loop in CASES:
        text, height = svg(title, source, destination, caption, loop)
        (ROOT / f"{name}.svg").write_text(text, encoding="utf-8")
        sizes[name] = height
    if "--png" in sys.argv:
        from playwright.sync_api import sync_playwright
        images = ROOT.parent / "images"
        with sync_playwright() as p:
            browser = p.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"])
            for name, height in sizes.items():
                page = browser.new_page(viewport={"width": 900, "height": height}, device_scale_factor=2)
                page.goto((ROOT / f"{name}.svg").as_uri())
                page.screenshot(path=str(images / f"schema-{name}.png"))
            browser.close()


if __name__ == "__main__":
    main()
