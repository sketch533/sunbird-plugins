const fs = require("fs");
const [exePath, locPath] = process.argv.slice(2);
const loc = JSON.parse(fs.readFileSync(locPath, "utf8"));
const locBase = BigInt(loc.base);
const res = loc.results || loc;
const fd = fs.openSync(exePath, "r");
const readAt = (off, len) => { const b = Buffer.alloc(len); fs.readSync(fd, b, 0, len, off); return b; };

const peOff = readAt(0, 64).readUInt32LE(0x3c);
const peHdr = readAt(peOff, 264);
const numSec = peHdr.readUInt16LE(6);
const optSize = peHdr.readUInt16LE(20);
const optOff = peOff + 24;
const opt = readAt(optOff, optSize);
const pdataRva = opt.readUInt32LE(112 + 24);
const pdataSize = opt.readUInt32LE(112 + 28);
const secBuf = readAt(optOff + optSize, numSec * 40);
const secs = [];
for (let i = 0; i < numSec; i++) {
  const o = i * 40;
  secs.push({ va: secBuf.readUInt32LE(o + 12), vsize: secBuf.readUInt32LE(o + 8), rsize: secBuf.readUInt32LE(o + 16), rptr: secBuf.readUInt32LE(o + 20) });
}
const imgBase = locBase - BigInt(secs[0].va);
const rvaToOff = (rva) => {
  for (const s of secs) if (rva >= s.va && rva < s.va + Math.max(s.vsize, s.rsize)) return s.rptr + (rva - s.va);
  return -1;
};
const pdata = readAt(rvaToOff(pdataRva), pdataSize);
const findFunc = (rva) => {
  for (let i = 0; i + 12 <= pdata.length; i += 12) {
    const b = pdata.readUInt32LE(i), e = pdata.readUInt32LE(i + 4);
    if (rva >= b && rva < e) return { begin: b, end: e, size: e - b };
  }
  return null;
};

const gpui = res["locate::gpui::gpui"]?.Ok || {};
const rvaOf = (v) => v ? Number(BigInt(v) - imgBase) : 0;
const divIntoAny = rvaOf(gpui.div_into_any);
const divChildDiv = rvaOf(gpui.div_child_div);
const divFlex = rvaOf(gpui.div_flex);

function analyze(name, addr) {
  if (!addr) return { kind: 0, note: "missing" };
  const rva = rvaOf(addr);
  const fn = findFunc(rva);
  if (!fn) return { kind: 0, note: "no-pdata" };
  const buf = readAt(rvaToOff(fn.begin), fn.size);

  let sretDisp = -1;
  for (let i = 0; i < Math.min(120, buf.length - 7); i++) {
    if (buf[i] === 0x48 && buf[i+1] === 0x89 && buf[i+2] === 0x8d && buf[i+5] === 0x00 && buf[i+6] === 0x00) {
      sretDisp = buf.readInt32LE(i + 3);
      break;
    }
  }
  if (sretDisp < 0) return { kind: 1, note: "no-sret-spill(assume-any)" };

  const d0 = sretDisp & 0xff, d1 = (sretDisp >> 8) & 0xff, d2 = (sretDisp >> 16) & 0xff, d3 = (sretDisp >> 24) & 0xff;
  let hits = [];
  let votesAny = 0, votesDiv = 0;
  for (let i = 80; i + 4 < buf.length; i++) {
    if (buf[i] === d0 && buf[i+1] === d1 && buf[i+2] === d2 && buf[i+3] === d3) {
      const ctxStart = Math.max(0, i - 4);
      const ctxEnd = Math.min(buf.length, i + 48);
      const slice = buf.slice(ctxStart, ctxEnd);
      let info = `+0x${(i-3).toString(16)}: ${slice.slice(0, 36).toString("hex")}`;
      for (let j = 0; j + 5 <= slice.length; j++) {
        if (slice[j] === 0xe8) {
          const tgt = (fn.begin + ctxStart + j + 5 + slice.readInt32LE(j + 1)) >>> 0;
          if (tgt === divIntoAny) { votesAny += 5; info += " [CALL div_into_any]"; }
          if (tgt === divChildDiv || tgt === divFlex) { votesDiv += 3; info += " [CALL div_op]"; }
        }
        if (slice[j] === 0xb9 && j + 5 <= slice.length) {
          const cnt = slice.readUInt32LE(j + 1);
          if (cnt === 0x88) { votesDiv += 5; info += " [MOV ECX,0x88]"; }
          if (cnt === 0x20) { votesAny += 5; info += " [MOV ECX,0x20]"; }
        }
      }
      const hex = slice.toString("hex");
      const m16 = (hex.match(/0f(11|29)/g) || []).length;
      if (m16 >= 2) { votesAny += 2; info += " [2x16B-store]"; }
      hits.push(info);
    }
  }
  const kind = votesDiv > votesAny ? 2 : 1;
  return { kind, note: `sret=[rbp+0x${sretDisp.toString(16)}] votes(any=${votesAny},div=${votesDiv})`, hits: hits.slice(-6) };
}

const ch = analyze("channel_row", res["channel::channel_row"]?.Ok?.func);
const dm = analyze("dm_row", res["rows::dm_row"]?.Ok?.func);
console.log(JSON.stringify({ ch, dm }, null, 2));
fs.closeSync(fd);
