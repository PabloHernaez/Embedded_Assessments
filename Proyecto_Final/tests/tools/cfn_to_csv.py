"""Convierte una grabacion .cfn del medidor USB FNIRSI FNB58 a CSV y resume el consumo.

Formato deducido de las propias grabaciones (FNIRSI no lo publica): una cabecera
corta y despues registros de 48 bytes, seis double little-endian por muestra, en
el orden de los objetos del software (VBUS, IBUS, PBUS, CAP, NRG) mas el tiempo:

  tension (V), corriente (A), potencia (W), carga CAP (Ah), energia NRG, tiempo (s)

La potencia es V*I y CAP coincide con la integral de la corriente. NRG vale
exactamente 1/4 de la energia integrada en las grabaciones a 100 sps (comprobado
el 28/11/2026), asi que la energia se calcula aqui a partir de la potencia y NRG
solo se copia al CSV.

  python tests/tools/cfn_to_csv.py medida.cfn
  python tests/tools/cfn_to_csv.py medida.cfn -o medida.csv --window 20:60 --window 75:128
  python tests/tools/cfn_to_csv.py medida.cfn --seconds-csv s.csv --svg s.svg \\
      --title "Etapa E3" --window "25:173:ECO-ESTACIONARIO"

Cada --window INICIO:FIN[:ETIQUETA] (segundos) imprime la corriente y la potencia
medias del tramo: sirve para comparar estados mantenidos (NORMAL, ECO-ACTIVO,
ESTACIONARIO). Con --svg el tramo se sombrea en la grafica con su etiqueta y su media.
--seconds-csv guarda la media de cada segundo, pequena para registrar como evidencia.
"""
import argparse
import math
import struct

RECORD = 48
FIELDS = "<6d"


def record(data, offset):
    return struct.unpack_from(FIELDS, data, offset)


def is_sample(r):
    volts, amps, watts = r[0], r[1], r[2]
    return 3.0 < volts < 30.0 and 0.0 <= amps < 10.0 and abs(watts - volts * amps) < 1e-3 + 0.01 * watts


def find_start(data):
    """Primer desplazamiento con tres muestras validas a paso de tiempo constante."""
    for offset in range(0, min(len(data), 4096)):
        try:
            a, b, c = (record(data, offset + k * RECORD) for k in range(3))
        except struct.error:
            break
        step = b[5] - a[5]
        if all(map(is_sample, (a, b, c))) and 0.0 < step < 1.0 and abs((c[5] - b[5]) - step) < 1e-6:
            return offset
    raise SystemExit("No se encontraron muestras: no parece una grabacion del FNB58")


def read_samples(path):
    data = open(path, "rb").read()
    offset = find_start(data)
    samples = []
    while offset + RECORD <= len(data):
        r = record(data, offset)
        if not is_sample(r):
            break
        samples.append(r)
        offset += RECORD
    return samples


def mean(values):
    return sum(values) / len(values) if values else float("nan")


def per_second(t, amps, watts):
    """Media de cada segundo entero: [(segundo, mA, mW)]."""
    buckets = {}
    for ts, i, p in zip(t, amps, watts):
        buckets.setdefault(int(ts), []).append((i, p))
    return [(s, mean([i for i, _ in v]) * 1e3, mean([p for _, p in v]) * 1e3)
            for s, v in sorted(buckets.items())]


def parse_window(text):
    parts = text.split(":", 2)
    return float(parts[0]), float(parts[1]), parts[2] if len(parts) > 2 else ""


def svg_chart(seconds, windows, title, path):
    """Corriente media por segundo con los tramos sombreados. Sin dependencias."""
    width, height = 860, 320
    left, right, top, bottom = 56, 16, 40, 44
    xs = [s for s, _, _ in seconds]
    ys = [i for _, i, _ in seconds]
    y_low = math.floor(min(ys) / 10.0) * 10.0 - 10.0
    y_high = math.ceil(max(ys) / 10.0) * 10.0
    x_high = max(xs) + 1

    def px(x):
        return left + (width - left - right) * x / x_high

    def py(y):
        return top + (height - top - bottom) * (y_high - y) / (y_high - y_low)

    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" '
           f'font-family="sans-serif" font-size="12">',
           f'<rect width="{width}" height="{height}" fill="#ffffff"/>',
           f'<text x="{left}" y="22" font-size="14" fill="#0b0b0b">{title}</text>']
    for start, end, label, amps_ma in windows:
        out.append(f'<rect x="{px(start):.1f}" y="{top}" width="{px(end) - px(start):.1f}" '
                   f'height="{height - top - bottom}" fill="#2a78d6" fill-opacity="0.08"/>')
        out.append(f'<text x="{(px(start) + px(end)) / 2:.1f}" y="{py(amps_ma) - 8:.1f}" '
                   f'text-anchor="middle" fill="#0c447c">{label} {amps_ma:.2f} mA</text>')
    y = y_low
    while y <= y_high + 1e-9:
        out.append(f'<line x1="{left}" x2="{width - right}" y1="{py(y):.1f}" y2="{py(y):.1f}" '
                   f'stroke="#e1e0d9"/>')
        out.append(f'<text x="{left - 6}" y="{py(y) + 4:.1f}" text-anchor="end" fill="#898781">{y:.0f}</text>')
        y += 10.0
    for x in range(0, int(x_high) + 1, 60):
        out.append(f'<text x="{px(x):.1f}" y="{height - bottom + 18}" text-anchor="middle" '
                   f'fill="#898781">{x}</text>')
    out.append(f'<text x="{(left + width - right) / 2}" y="{height - 8}" text-anchor="middle" '
               f'fill="#52514e">tiempo (s)</text>')
    out.append(f'<text x="14" y="{(top + height - bottom) / 2}" text-anchor="middle" fill="#52514e" '
               f'transform="rotate(-90 14 {(top + height - bottom) / 2})">corriente USB (mA)</text>')
    points = " ".join(f"{px(x):.1f},{py(y):.1f}" for x, y in zip(xs, ys))
    out.append(f'<polyline points="{points}" fill="none" stroke="#2a78d6" stroke-width="2" '
               f'stroke-linejoin="round"/>')
    out.append("</svg>")
    open(path, "w", encoding="utf-8").write("\n".join(out) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cfn")
    parser.add_argument("-o", "--csv", help="CSV de salida (por defecto, el mismo nombre con .csv)")
    parser.add_argument("--seconds-csv", help="CSV con la media de cada segundo")
    parser.add_argument("--svg", help="grafica SVG de la corriente media por segundo")
    parser.add_argument("--title", default="", help="titulo de la grafica")
    parser.add_argument("--window", action="append", default=[], metavar="INICIO:FIN[:ETIQUETA]",
                        help="tramo en segundos para promediar; se puede repetir")
    args = parser.parse_args()

    samples = read_samples(args.cfn)
    t = [s[5] for s in samples]
    amps = [s[1] for s in samples]
    watts = [s[2] for s in samples]
    duration = t[-1] - t[0]
    rate = (len(t) - 1) / duration if duration > 0 else float("nan")

    out = args.csv or args.cfn.rsplit(".", 1)[0] + ".csv"
    with open(out, "w", encoding="utf-8") as f:
        f.write("t_s,v_V,i_mA,p_mW,carga_mAh,nrg_medidor\n")
        for v, i, p, ah, other, ts in samples:
            f.write(f"{ts:.3f},{v:.5f},{i * 1e3:.3f},{p * 1e3:.3f},{ah * 1e3:.6f},{other:.9g}\n")

    energy_mwh = mean(watts) * 1e3 * duration / 3600.0
    print(f"{len(samples)} muestras a {rate:.0f} Hz, {duration:.1f} s -> {out}")
    print(f"Media: {mean(amps) * 1e3:.2f} mA, {mean(watts) * 1e3:.1f} mW; "
          f"energia {energy_mwh:.2f} mWh; carga {samples[-1][3] * 1e3:.3f} mAh (medidor)")

    shaded = []
    for window in args.window:
        start, end, label = parse_window(window)
        picked = [k for k, ts in enumerate(t) if start <= ts < end]
        if not picked:
            print(f"[{start:g}, {end:g}) s: sin muestras")
            continue
        amps_ma = mean([amps[k] for k in picked]) * 1e3
        print(f"[{start:g}, {end:g}) s {label}: {amps_ma:.2f} mA, "
              f"{mean([watts[k] for k in picked]) * 1e3:.1f} mW, n={len(picked)}")
        shaded.append((start, end, label, amps_ma))

    seconds = per_second(t, amps, watts)
    if args.seconds_csv:
        with open(args.seconds_csv, "w", encoding="utf-8") as f:
            f.write("segundo,i_mA,p_mW\n")
            for s, i, p in seconds:
                f.write(f"{s},{i:.2f},{p:.1f}\n")
    if args.svg:
        svg_chart(seconds, shaded, args.title, args.svg)


if __name__ == "__main__":
    main()
