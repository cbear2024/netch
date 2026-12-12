"""Generate editable SVG artwork and embedded SOUI4 PNGs with resvg-py==0.5.0."""

from pathlib import Path
from resvg_py import svg_to_bytes

ROOT = Path(__file__).resolve().parent
FRAME_WIDTH = 128
FRAME_HEIGHT = 44

# SOUI4 state order: normal, hover, pressed, disabled.
# Each row defines the gradient start, gradient end and border.
ROLES = {
    "primary": ("cut", (
        ("#A278FF", "#6442D6", "#CDB5FF"), ("#B690FF", "#7754E8", "#E3D3FF"),
        ("#6945CF", "#5135AD", "#AA8BF4"), ("#3F355D", "#2E2845", "#615578"),
    )),
    "hero": ("bolt", (
        ("#AD83FF", "#5C42D5", "#D6C2FF"), ("#C29BFF", "#7254F3", "#E8DEFF"),
        ("#7250DF", "#4932A9", "#AB90F6"), ("#45395D", "#30293F", "#675774"),
    )),
    "secondary": ("cut", (
        ("#26344C", "#192537", "#50617E"), ("#394A69", "#23334A", "#8094B9"),
        ("#212C42", "#141F31", "#526686"), ("#1D2638", "#171E2E", "#313C50"),
    )),
    "destructive": ("cut", (
        ("#402D42", "#2C2335", "#77536B"), ("#603950", "#3F293E", "#B47C99"),
        ("#482D43", "#302232", "#98677E"), ("#2B2737", "#201E2C", "#40384C"),
    )),
    "stop": ("bolt", (
        ("#633951", "#41283E", "#C583A4"), ("#804560", "#5D304B", "#E2ABC6"),
        ("#543247", "#372436", "#A46B88"), ("#403044", "#302638", "#694D64"),
    )),
    "navigation": ("flat", (
        ("none", "none", "none"), ("#28344D", "#1C2639", "#495876"),
        ("#403355", "#2C2942", "#6D5985"), ("none", "none", "none"),
    )),
    "selected": ("tab", (
        ("#40325D", "#2B2842", "#7D63AE"), ("#534174", "#373053", "#AC8DDF"),
        ("#382B56", "#26243C", "#9278C2"), ("#302941", "#242134", "#605477"),
    )),
    "dock": ("flat", (
        ("#21304B", "#172236", "#394B67"), ("#314564", "#22304A", "#667BA2"),
        ("#243450", "#19253B", "#53678B"), ("#1B2538", "#172032", "#303D56"),
    )),
    "dock_selected": ("tab", (
        ("#4E3774", "#352852", "#B195F4"), ("#69478C", "#483362", "#DBC5FF"),
        ("#483169", "#322549", "#A180E2"), ("#3C3159", "#2C2544", "#776492"),
    )),
    "close": ("flat", (
        ("none", "none", "none"), ("#613346", "#482738", "#9D5F77"),
        ("#492639", "#351D2F", "#805067"), ("none", "none", "none"),
    )),
}

OUTLINES = {
    "cut": '<path d="M12 1H116Q119 1 121 3L127 9V34Q127 37 124 40L121 43H9Q5 43 3 40L1 36V12Q1 9 4 7Z"/>',
    "bolt": '<path d="M18 1H116L127 12V31L115 43H12L1 32V17Z"/>',
    "flat": '<rect x="1" y="1" width="126" height="42" rx="10"/>',
    "tab": '<rect x="1" y="1" width="126" height="42" rx="10"/>',
}

GLYPHS = {
    "bolt": '<path d="M13 2 5 13h6l-1 9 9-12h-7l1-8Z" fill="currentColor" stroke="none"/>',
    "stop": '<rect x="6" y="6" width="12" height="12" rx="2" fill="currentColor" stroke="none"/>',
    "plus": '<path d="M12 5v14M5 12h14"/>',
    "minus": '<path d="M5 12h14"/>',
    "close": '<path d="m6 6 12 12M18 6 6 18"/>',
    "maximize": '<rect x="5" y="5" width="14" height="14" rx="2"/>',
    "previous": '<path d="m15 5-7 7 7 7"/>',
    "next": '<path d="m9 5 7 7-7 7"/>',
    "scan": '<path d="M9 4H5v4m10-4h4v4M5 16v4h4m10-4v4h-4M5 12h14"/>',
    "nodes": '<path d="M7 7h10M7 17h10M7 7v10m10-10v10"/><circle cx="7" cy="7" r="2.5" fill="#202A40"/>'
             '<circle cx="17" cy="7" r="2.5" fill="#202A40"/><circle cx="7" cy="17" r="2.5" fill="#202A40"/>'
             '<circle cx="17" cy="17" r="2.5" fill="#202A40"/>',
    "sliders": '<path d="M4 6h16M4 12h16M4 18h16"/><path d="M8 4v4m8 2v4m-5 2v4" stroke-width="3.5"/>',
    "clipboard": '<rect x="5" y="5" width="14" height="16" rx="2"/><rect x="9" y="3" width="6" height="5" rx="1" fill="#202A40"/>'
                 '<path d="M9 12h6m-6 4h6"/>',
    "file": '<path d="M7 3h7l5 5v13H5V5a2 2 0 0 1 2-2Zm7 0v6h5M8 13h8m-8 4h5"/>',
    "pulse": '<path d="M3 12h4l3-6 4 12 3-6h4"/>',
    "check": '<path d="m5 12 4 4L19 6"/>',
}


def svg(width, height, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
            f'viewBox="0 0 {width} {height}">\n{body}\n</svg>\n')


def strip(shape, states):
    definitions, frames = [], []
    for index, (top, bottom, border) in enumerate(states):
        fill = "none"
        if top != "none":
            fill = f"url(#fill{index})"
            definitions.append(f'<linearGradient id="fill{index}" x2="0" y2="1">'
                               f'<stop stop-color="{top}"/><stop offset="1" stop-color="{bottom}"/></linearGradient>')
        frame = [f'<g transform="translate({index * FRAME_WIDTH},0)">',
                 f'<g fill="{fill}" stroke="{border}" stroke-width="1.25" stroke-linejoin="round">',
                 OUTLINES[shape], '</g>']
        if shape == "tab" and index < 3:
            frame.append('<rect x="39" y="40" width="50" height="2" rx="1" fill="#C8AAFF" opacity=".85"/>')
        if shape == "bolt" and index < 3:
            frame.append('<path d="M11 25 4 32M115 7h-12" stroke="#EEE3FF" opacity=".55" stroke-linecap="round"/>')
        frame.append("</g>")
        frames.append("\n".join(frame))
    return svg(FRAME_WIDTH * len(states), FRAME_HEIGHT,
               "<defs>\n" + "\n".join(definitions) + "\n</defs>\n" + "\n".join(frames))


def save(name, markup):
    (ROOT / f"{name}.svg").write_text(markup, encoding="utf-8")
    (ROOT / f"{name}.png").write_bytes(svg_to_bytes(svg_string=markup, zoom=2))
    return f'{name.upper()} IMG "buttons/{name}.png"'


def main():
    resources = [save("btn_" + name, strip(shape, states)) for name, (shape, states) in ROLES.items()]
    for name, geometry in GLYPHS.items():
        markup = svg(24, 24, f'<g color="#ECE4FF" fill="none" stroke="currentColor" stroke-width="1.7" '
                             f'stroke-linecap="round" stroke-linejoin="round">{geometry}</g>')
        resources.append(save("icon_" + name, markup))
    (ROOT / "assets.rc").write_text("\n".join(resources) + "\n", encoding="ascii")


if __name__ == "__main__":
    main()
