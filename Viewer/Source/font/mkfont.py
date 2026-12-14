# Noto Sans CJK JP (TTC の JP) を必要な字に絞り、CFF → TrueType (二次曲線) に変換する
import sys
from fontTools.ttLib import TTCollection, TTFont, newTable
from fontTools import subset
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.ttGlyphPen import TTGlyphPen

def charset():
    cs = set(range(0x20, 0x7F)) | set(range(0xA0, 0x100))
    cs |= set(range(0x3000, 0x3100))          # 記号・ひらがな・カタカナ
    cs |= set(range(0xFF00, 0xFFF0))          # 全角英数
    cs |= set(range(0x2010, 0x2070)) | set(range(0x2100, 0x2200)) | set(range(0x2190, 0x2200)) | set(range(0x2460, 0x2500)) | set(range(0x2500, 0x2700))
    cs |= {0x00D7, 0x21B5, 0x2026, 0x2715, 0x2605, 0x2606, 0x25A0, 0x25A1, 0x25B8, 0x2191, 0x2192, 0x2193, 0x2190}
    # JIS 第 1・第 2 水準の漢字
    for b1 in range(0xB0, 0xF5):
        for b2 in range(0xA1, 0xFF):
            try:
                ch = bytes([b1, b2]).decode('euc_jp')
                cs.add(ord(ch))
            except Exception:
                pass
    return cs

def convert(src_ttc, out, weight_name):
    f = TTCollection(src_ttc).fonts[0]
    opts = subset.Options(); opts.layout_features = ['*']; opts.name_IDs = ['*']; opts.name_languages = ['*']
    opts.notdef_outline = True; opts.hinting = False
    sub = subset.Subsetter(opts); sub.populate(unicodes=charset()); sub.subset(f)
    gs = f.getGlyphSet(); order = f.getGlyphOrder()
    glyf = newTable('glyf'); glyf.glyphOrder = order; glyf.glyphs = {}
    for name in order:
        pen = TTGlyphPen(gs)
        try:
            gs[name].draw(Cu2QuPen(pen, 1.0, reverse_direction=True))
        except Exception:
            pass
        glyf.glyphs[name] = pen.glyph()
    del f['CFF ']
    if 'VORG' in f: del f['VORG']
    f['glyf'] = glyf
    f['loca'] = newTable('loca')
    f['maxp'].tableVersion = 0x00010000
    for a in ['maxZones','maxTwilightPoints','maxStorage','maxFunctionDefs','maxInstructionDefs','maxStackElements','maxSizeOfInstructions','maxComponentElements','maxPoints','maxContours','maxCompositePoints','maxCompositeContours','maxComponentDepth']:
        setattr(f['maxp'], a, 0)
    f['maxp'].maxZones = 1
    f['head'].indexToLocFormat = 1
    f['head'].glyphDataFormat = 0
    f.sfntVersion = '\x00\x01\x00\x00'
    # 名前を「GBC24 Noto Sans JP」にして、入っているフォントとぶつからないようにする
    for rec in f['name'].names:
        if rec.nameID in (1, 16):
            rec.string = 'GBC24 Noto Sans JP'
        elif rec.nameID in (4,):
            rec.string = 'GBC24 Noto Sans JP ' + weight_name
        elif rec.nameID in (6,):
            rec.string = 'GBC24NotoSansJP-' + weight_name
    f.save(out)
    print(out, len(order))

convert('/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc', 'NotoJP-Regular.ttf', 'Regular')
convert('/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc', 'NotoJP-Bold.ttf', 'Bold')
