import Foundation
import CoreGraphics
import CoreText

let args = CommandLine.arguments
guard args.count == 4 else {
    fputs("usage: patch_novaui_fonts <src_dir> <in_novaui.bin> <out_novaui.bin>\n", stderr)
    exit(1)
}
let srcDir  = args[1]
let inPath  = args[2]
let outPath = args[3]

func rd16(_ d: Data, _ o: Int) -> UInt16 {
    return UInt16(d[o]) | (UInt16(d[o+1]) << 8)
}
func rd32(_ d: Data, _ o: Int) -> UInt32 {
    return UInt32(d[o]) | (UInt32(d[o+1]) << 8) | (UInt32(d[o+2]) << 16) | (UInt32(d[o+3]) << 24)
}
func appU16(_ d: inout Data, _ v: UInt16) {
    var le = v.littleEndian
    d.append(Data(bytes: &le, count: 2))
}
func appU32(_ d: inout Data, _ v: UInt32) {
    var le = v.littleEndian
    d.append(Data(bytes: &le, count: 4))
}
func align4(_ d: inout Data) {
    while d.count % 4 != 0 { d.append(0) }
}

// 1. Scan all C/H string literals in srcDir for non-ASCII chars
var allUsed = Set<UInt16>()
let fm = FileManager.default
for fn in try fm.contentsOfDirectory(atPath: srcDir) where fn.hasSuffix(".c") || fn.hasSuffix(".h") {
    let raw = (try? String(contentsOfFile: "\(srcDir)/\(fn)", encoding: .utf8)) ?? ""
    // Remove block & line comments
    let noBlock = raw.replacingOccurrences(of: "/\\*[\\s\\S]*?\\*/", with: "", options: .regularExpression)
    let noLine  = noBlock.replacingOccurrences(of: "//.*", with: "", options: .regularExpression)
    let regex = try NSRegularExpression(pattern: "\"((?:\\\\.|[^\"\\\\])*)\"")
    let ns = noLine as NSString
    for m in regex.matches(in: noLine, range: NSRange(location: 0, length: ns.length)) {
        let s = ns.substring(with: m.range(at: 1))
        for sc in s.unicodeScalars where sc.value >= 0x80 && sc.value <= 0xFFFF {
            allUsed.insert(UInt16(sc.value))
        }
    }
}

// Include all gx9_ldr.c toast chars (从先找效有至默) + backup symbols so ZERO glyphs are ever missing in F0/F1/F2!
let f2ExtraStr = "从先找效有至默°—↔上设（）：删并除"
for sc in f2ExtraStr.unicodeScalars where sc.value >= 0x80 && sc.value <= 0xFFFF {
    allUsed.insert(UInt16(sc.value))
}
var f2Need = allUsed

let inData = try Data(contentsOf: URL(fileURLWithPath: inPath))
guard rd32(inData, 0) == 0x4955564E, rd32(inData, 4) == 4 else {
    fputs("Invalid NOVAUI.BIN v4 header\n", stderr)
    exit(1)
}

let f0Off = Int(rd32(inData, 12))
let f1Off = Int(rd32(inData, 16))
let f2Off = Int(rd32(inData, 20))
let badgeOff = Int(rd32(inData, 24))
let tailData = inData.subdata(in: badgeOff..<inData.count)

struct GlyphRec {
    var cp: UInt16
    var bx: Int8
    var by: Int8
    var w: UInt8
    var h: UInt8
    var adv: UInt8
    var flags: UInt8
    var pixels: Data
}

func parseFont(_ d: Data, _ start: Int, _ end: Int) -> (lineH: UInt16, ascent: UInt16, glyphs: [UInt16: GlyphRec]) {
    let lh = rd16(d, start)
    let asc = rd16(d, start + 2)
    let cnt = Int(rd16(d, start + 4))
    let tbl = start + 8
    let blobStart = tbl + cnt * 12
    var map = [UInt16: GlyphRec]()
    for i in 0..<cnt {
        let e = tbl + i * 12
        let off = Int(rd32(d, e))
        let cp = rd16(d, e + 4)
        let bx = Int8(bitPattern: d[e + 6])
        let by = Int8(bitPattern: d[e + 7])
        let w = d[e + 8]
        let h = d[e + 9]
        let adv = d[e + 10]
        let flags = d[e + 11]
        var px = Data()
        if w > 0 && h > 0 {
            let rb = (flags & 1) != 0 ? ((Int(w) + 1) / 2) : ((Int(w) + 3) / 4)
            let sz = Int(h) * rb
            let s0 = blobStart + off
            if s0 + sz <= end {
                px = d.subdata(in: s0..<(s0 + sz))
            }
        }
        map[cp] = GlyphRec(cp: cp, bx: bx, by: by, w: w, h: h, adv: adv, flags: flags, pixels: px)
    }
    return (lh, asc, map)
}

func rasterGlyph(cp: UInt16, font: CTFont, lineH: Int, ascent: Int, size: CGFloat) -> GlyphRec {
    let descent = max(2, lineH - ascent)
    let canvasW = Int(ceil(size * 2.2)) + 14
    let canvasH = lineH + 14
    let baseY = descent + 7
    var useFont = font
    var ch = UniChar(cp)
    var glyph: CGGlyph = 0
    if !CTFontGetGlyphsForCharacters(useFont, &ch, &glyph, 1) || glyph == 0 {
        let str = String(UnicodeScalar(cp)!) as CFString
        useFont = CTFontCreateForString(font, str, CFRange(location: 0, length: 1))
        CTFontGetGlyphsForCharacters(useFont, &ch, &glyph, 1)
    }
    var advSize = CGSize.zero
    CTFontGetAdvancesForGlyphs(useFont, .horizontal, &glyph, &advSize, 1)
    let adv = UInt8(min(255, max(1, Int(round(advSize.width)))))
    if glyph == 0 {
        return GlyphRec(cp: cp, bx: 0, by: 0, w: 0, h: 0, adv: adv, flags: 1, pixels: Data())
    }
    let cs = CGColorSpaceCreateDeviceGray()
    var buf = [UInt8](repeating: 0, count: canvasW * canvasH)
    let ctx = CGContext(data: &buf, width: canvasW, height: canvasH, bitsPerComponent: 8,
                        bytesPerRow: canvasW, space: cs, bitmapInfo: 0)!
    ctx.setAllowsAntialiasing(true)
    ctx.setShouldAntialias(true)
    ctx.setAllowsFontSmoothing(true)
    ctx.setShouldSmoothFonts(true)
    ctx.setFillColor(gray: 0, alpha: 1)
    ctx.fill(CGRect(x: 0, y: 0, width: canvasW, height: canvasH))
    ctx.setFillColor(gray: 1, alpha: 1)
    var pos = CGPoint(x: 7, y: CGFloat(baseY))
    CTFontDrawGlyphs(useFont, &glyph, &pos, 1, ctx)

    var minX = canvasW, minY = canvasH, maxX = -1, maxY = -1
    for y in 0..<canvasH {
        for x in 0..<canvasW {
            if buf[y * canvasW + x] >= 9 {
                if x < minX { minX = x }
                if x > maxX { maxX = x }
                if y < minY { minY = y }
                if y > maxY { maxY = y }
            }
        }
    }
    if maxX < minX {
        return GlyphRec(cp: cp, bx: 0, by: 0, w: 0, h: 0, adv: adv, flags: 1, pixels: Data())
    }
    let gw = maxX - minX + 1
    let gh = maxY - minY + 1
    let penTop = canvasH - baseY - ascent
    let bx = Int8(clamping: minX - 7)
    let by = Int8(clamping: minY - penTop)
    let rb = (gw + 1) / 2
    var px = Data()
    for y in 0..<gh {
        for xb in 0..<rb {
            let x0 = minX + xb * 2
            let v0 = Int(buf[(minY + y) * canvasW + x0])
            let p0 = UInt8(min(15, (v0 * 15 + 127) / 255))
            let p1: UInt8
            if xb * 2 + 1 < gw {
                let v1 = Int(buf[(minY + y) * canvasW + x0 + 1])
                p1 = UInt8(min(15, (v1 * 15 + 127) / 255))
            } else {
                p1 = 0
            }
            px.append((p0 << 4) | p1)
        }
    }
    return GlyphRec(cp: cp, bx: bx, by: by, w: UInt8(gw), h: UInt8(gh), adv: adv, flags: 1, pixels: px)
}

func pack2Bit(from4Bit px4: Data, w: Int, h: Int) -> Data {
    let rb4 = (w + 1) / 2
    let rb2 = (w + 3) / 4
    var out = Data()
    out.reserveCapacity(rb2 * h)
    for y in 0..<h {
        let rowOff = y * rb4
        for xb in 0..<rb2 {
            var byte: UInt8 = 0
            for k in 0..<4 {
                let x = xb * 4 + k
                var q2: UInt8 = 0
                if x < w {
                    let b4 = px4[rowOff + (x >> 1)]
                    let q4 = (x & 1) == 0 ? (b4 >> 4) : (b4 & 15)
                    q2 = (q4 >= 13) ? 3 : ((q4 >= 8) ? 2 : ((q4 >= 3) ? 1 : 0))
                }
                byte |= (q2 << (6 - k * 2))
            }
            out.append(byte)
        }
    }
    return out
}

func rebuildFont(old: (lineH: UInt16, ascent: UInt16, glyphs: [UInt16: GlyphRec]),
                 cjkFont: CTFont, size: CGFloat, keepSet: Set<UInt16>, addSet: Set<UInt16>,
                 pruneUnused: Bool, force2Bit: Bool = false) -> Data {
    var map = old.glyphs
    if pruneUnused {
        for cp in Array(map.keys) {
            if cp >= 0x80 && !keepSet.contains(cp) {
                map.removeValue(forKey: cp)
            }
        }
    }
    var added = 0
    for cp in addSet where map[cp] == nil {
        map[cp] = rasterGlyph(cp: cp, font: cjkFont, lineH: Int(old.lineH), ascent: Int(old.ascent), size: size)
        added += 1
    }
    let sortedCPs = map.keys.sorted()
    var blob = Data()
    var out = Data()
    appU16(&out, old.lineH)
    appU16(&out, old.ascent)
    appU16(&out, UInt16(sortedCPs.count))
    appU16(&out, 2)
    for cp in sortedCPs {
        var g = map[cp]!
        if force2Bit && (g.flags & 1) != 0 && !g.pixels.isEmpty {
            g.pixels = pack2Bit(from4Bit: g.pixels, w: Int(g.w), h: Int(g.h))
            g.flags = 0
        }
        let off: UInt32 = g.pixels.isEmpty ? 0 : UInt32(blob.count)
        appU32(&out, off)
        appU16(&out, g.cp)
        out.append(UInt8(bitPattern: g.bx))
        out.append(UInt8(bitPattern: g.by))
        out.append(contentsOf: [g.w, g.h, g.adv, g.flags])
        blob.append(g.pixels)
    }
    out.append(blob)
    align4(&out)
    print("  font lh=\(old.lineH): \(old.glyphs.count) -> \(sortedCPs.count) glyphs (+\(added) new, 2bit=\(force2Bit)), \(out.count) B")
    return out
}

let cjk2 = CTFontCreateWithName("PingFangSC-Semibold" as CFString, 24.5, nil)

let p2 = parseFont(inData, f2Off, badgeOff)
// Keep ONLY the largest font (F2, 24.5pt, FULL 4-bit AA, all 515 glyphs); delete F0 & F1 to free >100 KiB RAM!
let nf2 = rebuildFont(old: p2, cjkFont: cjk2, size: 24.5, keepSet: allUsed, addSet: f2Need, pruneUnused: true, force2Bit: false)

let hdrSize = 108
var body = Data()
let newF2 = UInt32(hdrSize + body.count); body.append(nf2); align4(&body)
let newF0 = newF2
let newF1 = newF2
let newBadge = UInt32(hdrSize + body.count)
let delta = Int(newBadge) - badgeOff
body.append(tailData)

var hdr = inData.subdata(in: 0..<hdrSize)
func setU32(_ d: inout Data, _ o: Int, _ v: UInt32) {
    d[o]   = UInt8(v & 0xff)
    d[o+1] = UInt8((v >> 8) & 0xff)
    d[o+2] = UInt8((v >> 16) & 0xff)
    d[o+3] = UInt8((v >> 24) & 0xff)
}
let totalSz = UInt32(hdrSize + body.count)
setU32(&hdr, 8, totalSz)
setU32(&hdr, 12, newF0)
setU32(&hdr, 16, newF1)
setU32(&hdr, 20, newF2)
// Shift badge, 3 home icons, 13 canisters, font_wm, m43_mask by delta
for idx in [6, 7, 8, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 25, 26] {
    let oldOff = Int(rd32(inData, idx * 4))
    if oldOff >= badgeOff {
        setU32(&hdr, idx * 4, UInt32(oldOff + delta))
    }
}

var outData = hdr
outData.append(body)
try outData.write(to: URL(fileURLWithPath: outPath))
print("WROTE \(outPath): \(outData.count) B (cap 221184 B, diff \(Int(outData.count) - 221184) B)")
