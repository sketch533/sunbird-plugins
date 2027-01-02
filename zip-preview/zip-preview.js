// @description Preview .zip attachments inside Discord without downloading the full archive (file tree, dangerous file warnings, inline text viewer)
// @version 1.0.0
// @author Shamil
// @permissions gateway discord-read http

const MAX_MSG_CACHE = 2000;
const MAX_ZIP_CACHE = 200;
const MAX_CONCURRENT = 2;
const TAIL_FETCH_BYTES = 65560;
const MAX_CD_BYTES = 4 * 1024 * 1024;
const MAX_ENTRY_COMP_BYTES = 2 * 1024 * 1024;

const DANGEROUS_EXTS = new Set([
  "exe", "bat", "cmd", "com", "scr", "pif", "msi", "msp",
  "ps1", "vbs", "vbe", "js", "jse", "wsf", "wsh", "hta",
  "jar", "dll", "cpl", "lnk", "reg", "inf", "sys", "apk",
  "sh", "appimage", "pyw",
]);

const DOC_MEDIA_EXTS = new Set([
  "pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "txt", "rtf",
  "png", "jpg", "jpeg", "gif", "webp", "bmp", "mp3", "mp4", "wav",
  "avi", "mkv", "mov", "zip", "rar", "7z", "csv", "json", "md",
]);

const msgCache = new Map(); // messageId -> { channelId, attachments }
const zipCache = new Map(); // key -> { status: "ok"|"err"|"skip", info?, error?, ts }
const inFlight = new Set();
const fetchQueue = [];
let activeFetches = 0;
const unsubs = [];
let accessory = null;
let alive = true;

function clampNum(v, lo, hi, fallback) {
  const n = Number(v);
  if (!Number.isFinite(n)) return fallback;
  return Math.max(lo, Math.min(hi, Math.round(n)));
}

const settings = phoenix.settings.define({
  enabled: {
    type: "switch",
    title: "Enable ZIP Preview",
    description: "Inspect .zip attachments via HTTP Range requests and add a Preview ZIP viewer",
    default: true,
    onChange: () => accessory?.update?.(),
  },
  autoPeek: {
    type: "switch",
    title: "Auto-peek archive summary in chat",
    description: "Automatically read the ZIP Central Directory (small Range fetch) to show file count and safety warnings under attachments",
    default: true,
    onChange: () => accessory?.update?.(),
  },
  maxAutoSizeMB: {
    type: "number",
    title: "Max archive size for auto-peek (MB, 1-500)",
    description: "Archives larger than this are only inspected when you click Preview ZIP",
    default: 50,
  },
  maxPreviewKB: {
    type: "number",
    title: "Max inline file preview size (KB, 4-512)",
    description: "Maximum uncompressed bytes decoded when inspecting a file inside an archive",
    default: 64,
  },
});

/* ---------------- Pure-JS Byte & UTF-8 Helpers ---------------- */
function u16le(b, o) {
  return b[o] | (b[o + 1] << 8);
}

function u32le(b, o) {
  return (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
}

function u64leNum(b, o) {
  const lo = u32le(b, o);
  const hi = u32le(b, o + 4);
  return hi * 4294967296 + lo;
}

function decodeUtf8OrLatin1(bytes) {
  let out = "";
  let i = 0;
  while (i < bytes.length) {
    const b0 = bytes[i++];
    if (b0 < 0x80) {
      out += String.fromCharCode(b0);
    } else if ((b0 & 0xe0) === 0xc0 && i < bytes.length) {
      const b1 = bytes[i];
      if ((b1 & 0xc0) === 0x80) {
        i++;
        out += String.fromCharCode(((b0 & 0x1f) << 6) | (b1 & 0x3f));
      } else {
        out += String.fromCharCode(b0);
      }
    } else if ((b0 & 0xf0) === 0xe0 && i + 1 < bytes.length) {
      const b1 = bytes[i], b2 = bytes[i + 1];
      if ((b1 & 0xc0) === 0x80 && (b2 & 0xc0) === 0x80) {
        i += 2;
        out += String.fromCharCode(((b0 & 0x0f) << 12) | ((b1 & 0x3f) << 6) | (b2 & 0x3f));
      } else {
        out += String.fromCharCode(b0);
      }
    } else if ((b0 & 0xf8) === 0xf0 && i + 2 < bytes.length) {
      const b1 = bytes[i], b2 = bytes[i + 1], b3 = bytes[i + 2];
      if ((b1 & 0xc0) === 0x80 && (b2 & 0xc0) === 0x80 && (b3 & 0xc0) === 0x80) {
        i += 3;
        const cp = (((b0 & 0x07) << 18) | ((b1 & 0x3f) << 12) | ((b2 & 0x3f) << 6) | (b3 & 0x3f)) - 0x10000;
        out += String.fromCharCode(0xd800 + (cp >> 10), 0xdc00 + (cp & 0x3ff));
      } else {
        out += String.fromCharCode(b0);
      }
    } else {
      out += String.fromCharCode(b0);
    }
  }
  return out;
}

function formatBytes(n) {
  if (!Number.isFinite(n) || n < 0) return "?";
  if (n < 1024) return `${n} B`;
  if (n < 1024 * 1024) return `${(n / 1024).toFixed(1)} KB`;
  if (n < 1024 * 1024 * 1024) return `${(n / (1024 * 1024)).toFixed(2)} MB`;
  return `${(n / (1024 * 1024 * 1024)).toFixed(2)} GB`;
}

function hex8(n) {
  return ((n >>> 0).toString(16).toUpperCase()).padStart(8, "0");
}

function toHexDump(bytes, maxLen) {
  const lim = Math.min(bytes.length, maxLen);
  const lines = [];
  for (let i = 0; i < lim; i += 16) {
    const addr = i.toString(16).toUpperCase().padStart(4, "0");
    let hex = "";
    let asc = "";
    for (let j = 0; j < 16; j++) {
      if (i + j < lim) {
        const c = bytes[i + j];
        hex += c.toString(16).toUpperCase().padStart(2, "0") + " ";
        asc += (c >= 32 && c < 127) ? String.fromCharCode(c) : ".";
      } else {
        hex += "   ";
      }
      if (j === 7) hex += " ";
    }
    lines.push(`${addr}: ${hex} |${asc}|`);
  }
  if (bytes.length > lim) {
    lines.push(`... (${bytes.length - lim} more bytes)`);
  }
  return lines.join("\n");
}

function looksBinary(bytes) {
  const n = Math.min(bytes.length, 4096);
  if (n === 0) return false;
  let ctrl = 0;
  for (let i = 0; i < n; i++) {
    const c = bytes[i];
    if (c === 0) return true;
    if (c < 9 || (c > 13 && c < 32)) ctrl++;
  }
  return ctrl > n * 0.2;
}

/* ---------------- Pure-JS RFC 1951 Raw DEFLATE Inflater ---------------- */
const LEN_BASE = [
  3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
  35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258,
];
const LEN_EXTRA = [
  0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
  3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0,
];
const DIST_BASE = [
  1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
  257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577,
];
const DIST_EXTRA = [
  0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
  7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13,
];
const CL_ORDER = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15];

function buildHuffman(lengths) {
  let maxLen = 0;
  for (let i = 0; i < lengths.length; i++) {
    if (lengths[i] > maxLen) maxLen = lengths[i];
  }
  if (maxLen === 0) return { maxLen: 1, table: new Int32Array(2).fill(-1) };
  const counts = new Int32Array(maxLen + 1);
  for (let i = 0; i < lengths.length; i++) {
    if (lengths[i] > 0) counts[lengths[i]]++;
  }
  const nextCode = new Int32Array(maxLen + 1);
  let code = 0;
  for (let bits = 1; bits <= maxLen; bits++) {
    code = (code + counts[bits - 1]) << 1;
    nextCode[bits] = code;
  }
  const size = 1 << maxLen;
  const table = new Int32Array(size).fill(-1);
  for (let sym = 0; sym < lengths.length; sym++) {
    const len = lengths[sym];
    if (len === 0) continue;
    let c = nextCode[len]++;
    // Bit-reverse code of width len for LSB-first DEFLATE stream
    let rev = 0;
    for (let b = 0; b < len; b++) {
      rev = (rev << 1) | (c & 1);
      c >>= 1;
    }
    const val = (sym << 5) | len;
    const step = 1 << len;
    for (let idx = rev; idx < size; idx += step) {
      table[idx] = val;
    }
  }
  return { maxLen, table };
}

const FIXED_LIT_TREE = (() => {
  const lens = new Uint8Array(288);
  for (let i = 0; i <= 143; i++) lens[i] = 8;
  for (let i = 144; i <= 255; i++) lens[i] = 9;
  for (let i = 256; i <= 279; i++) lens[i] = 7;
  for (let i = 280; i <= 287; i++) lens[i] = 8;
  return buildHuffman(lens);
})();

const FIXED_DIST_TREE = (() => {
  const lens = new Uint8Array(32).fill(5);
  return buildHuffman(lens);
})();

function inflateRaw(src, maxOutBytes) {
  let bytePos = 0;
  let bitBuf = 0;
  let bitCnt = 0;
  const srcLen = src.length;
  const out = [];
  let truncated = false;

  function ensureBits(n) {
    while (bitCnt < n) {
      if (bytePos >= srcLen) return false;
      bitBuf |= src[bytePos++] << bitCnt;
      bitCnt += 8;
    }
    return true;
  }

  function readBits(n) {
    if (n === 0) return 0;
    if (!ensureBits(n)) throw new Error("Unexpected end of DEFLATE stream");
    const v = bitBuf & ((1 << n) - 1);
    bitBuf >>>= n;
    bitCnt -= n;
    return v;
  }

  function decodeSym(tree) {
    const mask = (1 << tree.maxLen) - 1;
    if (bitCnt < tree.maxLen) {
      while (bitCnt < tree.maxLen && bytePos < srcLen) {
        bitBuf |= src[bytePos++] << bitCnt;
        bitCnt += 8;
      }
    }
    const entry = tree.table[bitBuf & mask];
    if (entry < 0) throw new Error("Invalid Huffman code");
    const len = entry & 31;
    if (len > bitCnt) throw new Error("Unexpected end of DEFLATE stream");
    bitBuf >>>= len;
    bitCnt -= len;
    return entry >>> 5;
  }

  let bfinal = 0;
  do {
    bfinal = readBits(1);
    const btype = readBits(2);
    if (btype === 0) {
      // Stored (uncompressed) block
      bitBuf = 0;
      bitCnt = 0;
      if (bytePos + 4 > srcLen) throw new Error("Truncated stored block header");
      const len = src[bytePos] | (src[bytePos + 1] << 8);
      const nlen = src[bytePos + 2] | (src[bytePos + 3] << 8);
      bytePos += 4;
      if (((len ^ 0xffff) & 0xffff) !== nlen) throw new Error("Corrupt stored block length");
      if (bytePos + len > srcLen) throw new Error("Truncated stored block data");
      for (let i = 0; i < len; i++) {
        if (out.length >= maxOutBytes) { truncated = true; break; }
        out.push(src[bytePos + i]);
      }
      bytePos += len;
      if (truncated) break;
    } else if (btype === 1 || btype === 2) {
      let litTree = FIXED_LIT_TREE;
      let distTree = FIXED_DIST_TREE;
      if (btype === 2) {
        const hlit = readBits(5) + 257;
        const hdist = readBits(5) + 1;
        const hclen = readBits(4) + 4;
        const clLens = new Uint8Array(19);
        for (let i = 0; i < hclen; i++) {
          clLens[CL_ORDER[i]] = readBits(3);
        }
        const clTree = buildHuffman(clLens);
        const total = hlit + hdist;
        const lens = new Uint8Array(total);
        let idx = 0;
        while (idx < total) {
          const sym = decodeSym(clTree);
          if (sym < 16) {
            lens[idx++] = sym;
          } else if (sym === 16) {
            if (idx === 0) throw new Error("Invalid repeat code");
            const rep = readBits(2) + 3;
            const prev = lens[idx - 1];
            for (let r = 0; r < rep && idx < total; r++) lens[idx++] = prev;
          } else if (sym === 17) {
            const rep = readBits(3) + 3;
            for (let r = 0; r < rep && idx < total; r++) lens[idx++] = 0;
          } else if (sym === 18) {
            const rep = readBits(7) + 11;
            for (let r = 0; r < rep && idx < total; r++) lens[idx++] = 0;
          } else {
            throw new Error("Invalid code length symbol");
          }
        }
        litTree = buildHuffman(lens.subarray(0, hlit));
        distTree = buildHuffman(lens.subarray(hlit));
      }

      while (true) {
        const sym = decodeSym(litTree);
        if (sym < 256) {
          if (out.length >= maxOutBytes) { truncated = true; break; }
          out.push(sym);
        } else if (sym === 256) {
          break;
        } else {
          const lIdx = sym - 257;
          if (lIdx < 0 || lIdx >= LEN_BASE.length) throw new Error("Invalid length symbol");
          const length = LEN_BASE[lIdx] + readBits(LEN_EXTRA[lIdx]);
          const dSym = decodeSym(distTree);
          if (dSym < 0 || dSym >= DIST_BASE.length) throw new Error("Invalid distance symbol");
          const dist = DIST_BASE[dSym] + readBits(DIST_EXTRA[dSym]);
          if (dist > out.length) throw new Error("Invalid back-reference distance");
          for (let k = 0; k < length; k++) {
            if (out.length >= maxOutBytes) { truncated = true; break; }
            out.push(out[out.length - dist]);
          }
          if (truncated) break;
        }
      }
      if (truncated) break;
    } else {
      throw new Error("Invalid DEFLATE block type 3");
    }
  } while (!bfinal);

  return { data: new Uint8Array(out), truncated };
}

/* ---------------- ZIP Security & Structure Analysis ---------------- */
function analyzeEntrySafety(name, isDir, isEncrypted) {
  const warnings = [];
  let level = "safe"; // "safe" | "warn" | "danger"

  const normalized = String(name || "").replace(/\\/g, "/");
  if (normalized.startsWith("/") || /^[a-zA-Z]:/.test(normalized) || normalized.split("/").includes("..")) {
    warnings.push("Path traversal (.. / absolute path)");
    level = "danger";
  }

  if (!isDir) {
    const base = normalized.split("/").pop() || "";
    const parts = base.split(".");
    if (parts.length >= 2) {
      const ext = parts[parts.length - 1].toLowerCase();
      if (DANGEROUS_EXTS.has(ext)) {
        if (parts.length >= 3) {
          const prevExt = parts[parts.length - 2].toLowerCase();
          if (DOC_MEDIA_EXTS.has(prevExt)) {
            warnings.push(`Double extension (.${prevExt}.${ext})`);
          } else {
            warnings.push(`Executable/script (.${ext})`);
          }
        } else {
          warnings.push(`Executable/script (.${ext})`);
        }
        level = "danger";
      }
    }
  }

  if (isEncrypted) {
    warnings.push("Password-encrypted");
    if (level === "safe") level = "warn";
  }

  return { level, warnings };
}

function methodLabel(m) {
  if (m === 0) return "Stored";
  if (m === 8) return "Deflate";
  if (m === 9) return "Deflate64";
  if (m === 12) return "BZip2";
  if (m === 14) return "LZMA";
  if (m === 93) return "Zstd";
  if (m === 99) return "AES";
  return `Method ${m}`;
}

function parseCentralDirectory(cdBytes) {
  const entries = [];
  let pos = 0;
  let totalUncomp = 0;
  let fileCount = 0;
  let dirCount = 0;
  let dangerCount = 0;
  let encryptedCount = 0;

  while (pos + 46 <= cdBytes.length) {
    const sig = u32le(cdBytes, pos);
    if (sig !== 0x02014b50) break;

    const flags = u16le(cdBytes, pos + 8);
    const method = u16le(cdBytes, pos + 10);
    const crc32 = u32le(cdBytes, pos + 16);
    let compSize = u32le(cdBytes, pos + 20);
    let uncompSize = u32le(cdBytes, pos + 24);
    const nameLen = u16le(cdBytes, pos + 28);
    const extraLen = u16le(cdBytes, pos + 30);
    const commentLen = u16le(cdBytes, pos + 32);
    let localHeaderOffset = u32le(cdBytes, pos + 42);

    if (pos + 46 + nameLen + extraLen + commentLen > cdBytes.length) break;

    const nameBytes = cdBytes.subarray(pos + 46, pos + 46 + nameLen);
    const extraStart = pos + 46 + nameLen;
    const extraEnd = extraStart + extraLen;

    // Parse ZIP64 extra field (0x0001) when 32-bit fields are 0xFFFFFFFF
    if (uncompSize === 0xffffffff || compSize === 0xffffffff || localHeaderOffset === 0xffffffff) {
      let ep = extraStart;
      while (ep + 4 <= extraEnd) {
        const eid = u16le(cdBytes, ep);
        const esz = u16le(cdBytes, ep + 2);
        ep += 4;
        if (ep + esz > extraEnd) break;
        if (eid === 0x0001) {
          let xp = ep;
          if (uncompSize === 0xffffffff && xp + 8 <= ep + esz) { uncompSize = u64leNum(cdBytes, xp); xp += 8; }
          if (compSize === 0xffffffff && xp + 8 <= ep + esz) { compSize = u64leNum(cdBytes, xp); xp += 8; }
          if (localHeaderOffset === 0xffffffff && xp + 8 <= ep + esz) { localHeaderOffset = u64leNum(cdBytes, xp); xp += 8; }
          break;
        }
        ep += esz;
      }
    }

    const name = decodeUtf8OrLatin1(nameBytes);
    const isDir = name.endsWith("/") || name.endsWith("\\");
    const isEncrypted = (flags & 1) !== 0;
    const safety = analyzeEntrySafety(name, isDir, isEncrypted);

    if (isDir) dirCount++;
    else fileCount++;
    if (safety.level === "danger") dangerCount++;
    if (isEncrypted) encryptedCount++;
    totalUncomp += uncompSize;

    entries.push({
      name,
      nameBytesLen: nameLen,
      method,
      flags,
      crc32,
      compSize,
      uncompSize,
      localHeaderOffset,
      isDir,
      isEncrypted,
      safety,
    });

    pos = extraEnd + commentLen;
  }

  return {
    entries,
    fileCount,
    dirCount,
    dangerCount,
    encryptedCount,
    totalUncomp,
  };
}

function findEocd(buf) {
  const minPos = Math.max(0, buf.length - 65557);
  for (let i = buf.length - 22; i >= minPos; i--) {
    if (u32le(buf, i) === 0x06054b50) {
      const commentLen = u16le(buf, i + 20);
      if (i + 22 + commentLen <= buf.length) return i;
    }
  }
  return -1;
}

async function fetchBytesRange(url, start, end) {
  const headers = {};
  if (Number.isFinite(start) && start >= 0) {
    headers.Range = Number.isFinite(end) && end >= start
      ? `bytes=${Math.floor(start)}-${Math.floor(end)}`
      : `bytes=${Math.floor(start)}-`;
  }
  const res = await phoenix.fetch(url, { headers });
  if (!res.ok && res.status !== 206) {
    throw new Error(`HTTP ${res.status}`);
  }
  const bytes = res.bytes();
  return { status: res.status, bytes };
}

async function fetchZipDirectory(att) {
  const url = att.url;
  const knownSize = Number(att.size);
  let tailStart = NaN;
  let tailEnd = NaN;

  if (Number.isFinite(knownSize) && knownSize > 0) {
    if (knownSize <= TAIL_FETCH_BYTES) {
      tailStart = 0;
      tailEnd = knownSize - 1;
    } else {
      tailStart = knownSize - TAIL_FETCH_BYTES;
      tailEnd = knownSize - 1;
    }
  }

  const tailRes = Number.isFinite(tailStart)
    ? await fetchBytesRange(url, tailStart, tailEnd)
    : await fetchBytesRange(url, NaN, NaN);

  const tail = tailRes.bytes;
  if (!tail || tail.length < 22) throw new Error("Archive too small or empty");

  const baseOffset = (tailRes.status === 206 && Number.isFinite(tailStart)) ? tailStart : 0;
  const eocdPos = findEocd(tail);
  if (eocdPos < 0) throw new Error("ZIP End-of-Central-Directory not found");

  let cdSize = u32le(tail, eocdPos + 12);
  let cdOffset = u32le(tail, eocdPos + 16);

  // Check ZIP64 EOCD Locator immediately before EOCD
  if ((cdOffset === 0xffffffff || cdSize === 0xffffffff) && eocdPos >= 20) {
    const locPos = eocdPos - 20;
    if (u32le(tail, locPos) === 0x07064b50) {
      const z64Off = u64leNum(tail, locPos + 8);
      if (z64Off >= baseOffset && z64Off + 56 <= baseOffset + tail.length) {
        const zpos = z64Off - baseOffset;
        if (u32le(tail, zpos) === 0x06064b50) {
          cdSize = u64leNum(tail, zpos + 40);
          cdOffset = u64leNum(tail, zpos + 48);
        }
      } else {
        const zRes = await fetchBytesRange(url, z64Off, z64Off + 63);
        if (zRes.bytes.length >= 56 && u32le(zRes.bytes, 0) === 0x06064b50) {
          cdSize = u64leNum(zRes.bytes, 40);
          cdOffset = u64leNum(zRes.bytes, 48);
        }
      }
    }
  }

  if (cdSize > MAX_CD_BYTES) {
    throw new Error(`Central Directory too large (${formatBytes(cdSize)})`);
  }

  let cdBytes;
  if (cdSize === 0) {
    cdBytes = new Uint8Array(0);
  } else if (cdOffset >= baseOffset && cdOffset + cdSize <= baseOffset + tail.length) {
    cdBytes = tail.subarray(cdOffset - baseOffset, cdOffset - baseOffset + cdSize);
  } else {
    const cdRes = await fetchBytesRange(url, cdOffset, cdOffset + cdSize - 1);
    cdBytes = cdRes.bytes;
  }

  const parsed = parseCentralDirectory(cdBytes);
  if (parsed.entries.length === 0 && cdSize > 0) {
    throw new Error("Failed to parse ZIP entries");
  }
  return parsed;
}

async function readEntryPreview(att, entry) {
  if (entry.isDir) return { text: "(Directory)", isBinary: false, truncated: false };
  if (entry.isEncrypted) return { text: "Encrypted entry cannot be previewed.", isBinary: false, truncated: false };
  if (entry.method !== 0 && entry.method !== 8) {
    return { text: `Unsupported compression method: ${methodLabel(entry.method)}`, isBinary: false, truncated: false };
  }
  if (entry.compSize > MAX_ENTRY_COMP_BYTES) {
    return { text: `Entry compressed size too large for inline preview (${formatBytes(entry.compSize)}).`, isBinary: false, truncated: false };
  }

  const maxOut = clampNum(settings.maxPreviewKB, 4, 512, 64) * 1024;
  const knownSize = Number(att.size);
  const start = entry.localHeaderOffset;
  let end = start + 30 + entry.nameBytesLen + 512 + entry.compSize;
  if (Number.isFinite(knownSize) && knownSize > 0) {
    end = Math.min(end, knownSize - 1);
  }

  const res = await fetchBytesRange(att.url, start, end);
  const buf = res.bytes;
  const localOff = (res.status === 206) ? 0 : start;
  if (localOff + 30 > buf.length) throw new Error("Truncated Local File Header");
  if (u32le(buf, localOff) !== 0x04034b50) throw new Error("Invalid Local File Header signature");

  const lfhNameLen = u16le(buf, localOff + 26);
  const lfhExtraLen = u16le(buf, localOff + 28);
  let dataStart = localOff + 30 + lfhNameLen + lfhExtraLen;
  let dataEnd = dataStart + entry.compSize;

  // Handle rare case where extra field exceeded initial 512-byte slack
  if (dataEnd > buf.length && res.status === 206) {
    const absStart = start + 30 + lfhNameLen + lfhExtraLen;
    const exactRes = await fetchBytesRange(att.url, absStart, absStart + entry.compSize - 1);
    const compBytes = exactRes.bytes.subarray(0, entry.compSize);
    return decodeEntryPayload(compBytes, entry.method, maxOut);
  }

  const compBytes = buf.subarray(dataStart, Math.min(buf.length, dataEnd));
  return decodeEntryPayload(compBytes, entry.method, maxOut);
}

function decodeEntryPayload(compBytes, method, maxOut) {
  let data;
  let truncated = false;
  if (method === 0) {
    if (compBytes.length > maxOut) {
      data = compBytes.subarray(0, maxOut);
      truncated = true;
    } else {
      data = compBytes;
    }
  } else {
    const inf = inflateRaw(compBytes, maxOut);
    data = inf.data;
    truncated = inf.truncated;
  }

  if (looksBinary(data)) {
    return {
      text: `[Binary file — hex preview]\n${toHexDump(data, 512)}`,
      isBinary: true,
      truncated,
    };
  }
  const text = decodeUtf8OrLatin1(data);
  return { text, isBinary: false, truncated };
}

/* ---------------- Message Cache & Queue ---------------- */
function isZipAttachment(att) {
  if (!att || !att.url) return false;
  const fn = String(att.filename || "").toLowerCase();
  const ct = String(att.content_type || "").toLowerCase();
  return fn.endsWith(".zip") || ct === "application/zip" || ct === "application/x-zip-compressed";
}

function getZipAttachments(msg) {
  const list = Array.isArray(msg?.attachments) ? msg.attachments : [];
  return list.filter(isZipAttachment);
}

function rememberMsg(msg) {
  if (!msg || !msg.id) return;
  const zips = getZipAttachments(msg);
  if (zips.length === 0) return;
  const id = String(msg.id);
  if (msgCache.has(id)) msgCache.delete(id);
  else if (msgCache.size >= MAX_MSG_CACHE) {
    const oldest = msgCache.keys().next().value;
    if (oldest !== undefined) msgCache.delete(oldest);
  }
  msgCache.set(id, {
    channelId: msg.channel_id ? String(msg.channel_id) : null,
    attachments: zips,
  });
}

function cacheKey(att) {
  return String(att.id || att.url);
}

function setZipCache(key, entry) {
  if (zipCache.has(key)) zipCache.delete(key);
  else if (zipCache.size >= MAX_ZIP_CACHE) {
    const oldest = zipCache.keys().next().value;
    if (oldest !== undefined) zipCache.delete(oldest);
  }
  zipCache.set(key, entry);
}

function pumpQueue() {
  while (alive && activeFetches < MAX_CONCURRENT && fetchQueue.length > 0) {
    const job = fetchQueue.shift();
    activeFetches++;
    fetchZipDirectory(job.att)
      .then((info) => {
        setZipCache(job.key, { status: "ok", info, ts: Date.now() });
      })
      .catch((err) => {
        setZipCache(job.key, { status: "err", error: String(err?.message ?? err), ts: Date.now() });
      })
      .finally(() => {
        inFlight.delete(job.key);
        activeFetches--;
        if (alive && job.msgId) accessory?.update?.(job.msgId);
        pumpQueue();
      });
  }
}

function enqueuePeek(att, msgId) {
  const key = cacheKey(att);
  if (zipCache.has(key) || inFlight.has(key)) return;
  const maxBytes = clampNum(settings.maxAutoSizeMB, 1, 500, 50) * 1024 * 1024;
  if (Number.isFinite(Number(att.size)) && Number(att.size) > maxBytes) {
    setZipCache(key, { status: "skip", error: "Too large for auto-peek", ts: Date.now() });
    return;
  }
  inFlight.add(key);
  fetchQueue.push({ key, att, msgId });
  pumpQueue();
}

function summaryForZips(zips, msgId) {
  const parts = [];
  let worstColor = 0xFFB5BAC1;
  let anyCached = false;

  for (const att of zips) {
    const key = cacheKey(att);
    const c = zipCache.get(key);
    if (!c) {
      if (settings.autoPeek) enqueuePeek(att, msgId);
      continue;
    }
    if (c.status === "ok" && c.info) {
      anyCached = true;
      const info = c.info;
      let line = `📦 ${att.filename}: ${info.fileCount} files (${formatBytes(info.totalUncomp)})`;
      if (info.dangerCount > 0) {
        line += ` • ⚠️ ${info.dangerCount} suspicious`;
        worstColor = 0xFFFA777C;
      } else if (info.encryptedCount > 0) {
        line += ` • 🔒 ${info.encryptedCount} encrypted`;
        if (worstColor !== 0xFFFA777C) worstColor = 0xFFF0B232;
      }
      parts.push(line);
    } else if (c.status === "skip") {
      anyCached = true;
      parts.push(`📦 ${att.filename}: ${formatBytes(Number(att.size))} (click Preview ZIP)`);
    }
  }

  if (!anyCached || parts.length === 0) return null;
  return { text: parts.join("  |  "), color: worstColor };
}

/* ---------------- Interactive Archive Viewer ---------------- */
async function resolveZipAttachments(ctx) {
  if (ctx?.message) {
    rememberMsg(ctx.message);
    const z = getZipAttachments(ctx.message);
    if (z.length > 0) return z;
  }
  const id = ctx?.messageId ? String(ctx.messageId) : "";
  if (id && msgCache.has(id)) return msgCache.get(id).attachments;
  if (id && ctx?.channelId) {
    try {
      const res = await phoenix.discord.get(`/channels/${ctx.channelId}/messages?around=${id}&limit=1`);
      if (res.ok) {
        const list = res.json();
        const found = Array.isArray(list) ? list.find((m) => String(m?.id) === id) : null;
        if (found) {
          rememberMsg(found);
          return getZipAttachments(found);
        }
      }
    } catch (_) {}
  }
  return [];
}

function entryIcon(e) {
  if (e.safety.level === "danger") return "⚠️";
  if (e.isEncrypted) return "🔒";
  if (e.isDir) return "📁";
  return "📄";
}

function openZipViewer(att) {
  const key = cacheKey(att);
  let info = zipCache.get(key)?.status === "ok" ? zipCache.get(key).info : null;
  let loadError = null;
  let filterText = "";
  let selectedIdx = 0;
  let previewState = null; // { entryName, loading, text, error, truncated }

  const title = `ZIP Preview — ${att.filename}`;
  const page = phoenix.ui.openPage({
    title,
    sections: [
      { type: "text", title: "Loading archive…", text: `Fetching Central Directory for ${att.filename} (${formatBytes(Number(att.size))})` },
    ],
  });

  function renderPage() {
    if (!info) {
      if (loadError) {
        page.update?.({
          title,
          sections: [
            { type: "notice", title: "Failed to read ZIP", text: loadError, variant: "danger" },
            {
              type: "buttons",
              buttons: [{
                label: "Retry",
                primary: true,
                onPress: () => { loadError = null; renderPage(); startLoad(); },
              }],
            },
          ],
        });
      }
      return;
    }

    const q = filterText.trim().toLowerCase();
    const filtered = [];
    for (let i = 0; i < info.entries.length; i++) {
      const e = info.entries[i];
      if (!q || e.name.toLowerCase().includes(q)) filtered.push(e);
    }
    if (selectedIdx >= filtered.length) selectedIdx = Math.max(0, filtered.length - 1);
    const sel = filtered[selectedIdx] || null;

    const sections = [];
    if (info.dangerCount > 0) {
      const badNames = info.entries
        .filter((e) => e.safety.level === "danger")
        .slice(0, 5)
        .map((e) => `${e.name} (${e.safety.warnings.join(", ")})`)
        .join("\n");
      sections.push({
        type: "notice",
        variant: "danger",
        title: `⚠️ ${info.dangerCount} suspicious file(s) detected`,
        text: badNames + (info.dangerCount > 5 ? `\n...and ${info.dangerCount - 5} more` : ""),
      });
    }

    sections.push({
      type: "text",
      title: "Archive Summary",
      text: `${info.fileCount} files, ${info.dirCount} folders • Archive: ${formatBytes(Number(att.size))} • Uncompressed: ${formatBytes(info.totalUncomp)}${info.encryptedCount > 0 ? ` • 🔒 ${info.encryptedCount} encrypted` : ""}`,
    });

    sections.push({
      type: "field",
      title: "Filter files",
      description: `Showing ${filtered.length} of ${info.entries.length} entries`,
      value: filterText,
      onInput(val) {
        filterText = String(val || "");
        selectedIdx = 0;
        renderPage();
      },
    });

    const panesLines = [];
    if (sel) {
      panesLines.push({ text: sel.name, style: "heading" });
      panesLines.push({ text: sel.isDir ? "Directory" : "File", style: "muted" });
      panesLines.push({ text: `Uncompressed: ${formatBytes(sel.uncompSize)}`, style: "body" });
      panesLines.push({ text: `Compressed: ${formatBytes(sel.compSize)}`, style: "body" });
      panesLines.push({ text: `Method: ${methodLabel(sel.method)}`, style: "label" });
      panesLines.push({ text: `CRC32: 0x${hex8(sel.crc32)}`, style: "muted" });
      if (sel.safety.warnings.length > 0) {
        panesLines.push({
          text: `Warning: ${sel.safety.warnings.join("; ")}`,
          style: "body",
          dot: sel.safety.level === "danger" ? 0xFA777C : 0xF0B232,
        });
      } else {
        panesLines.push({ text: "No suspicious indicators", style: "muted", dot: 0x57F287 });
      }
    } else {
      panesLines.push({ text: "No matching entries", style: "muted" });
    }

    sections.push({
      type: "panes",
      width: 260,
      height: 320,
      items: filtered.slice(0, 500).map((e, idx) => ({
        label: `${entryIcon(e)} ${e.name}`,
        selected: idx === selectedIdx,
        onPress() {
          selectedIdx = idx;
          if (previewState && previewState.entryName !== e.name) previewState = null;
          renderPage();
        },
      })),
      lines: panesLines,
    });

    const btns = [];
    if (sel && !sel.isDir && !sel.isEncrypted && (sel.method === 0 || sel.method === 8)) {
      btns.push({
        label: previewState?.entryName === sel.name && previewState?.loading ? "Loading…" : "Inspect content",
        primary: true,
        onPress() {
          const target = sel;
          previewState = { entryName: target.name, loading: true, text: "", error: null, truncated: false };
          renderPage();
          readEntryPreview(att, target)
            .then((res) => {
              if (previewState?.entryName !== target.name) return;
              previewState = { entryName: target.name, loading: false, text: res.text, error: null, truncated: res.truncated };
              renderPage();
            })
            .catch((err) => {
              if (previewState?.entryName !== target.name) return;
              previewState = { entryName: target.name, loading: false, text: "", error: String(err?.message ?? err), truncated: false };
              renderPage();
            });
        },
      });
    }
    if (previewState?.text) {
      btns.push({
        label: "Copy preview",
        onPress() {
          phoenix.ui.copy(previewState.text);
          phoenix.ui.toast("Copied preview text");
        },
      });
    }
    btns.push({
      label: "Copy file list",
      onPress() {
        const listText = info.entries.map((e) => e.name).join("\n");
        phoenix.ui.copy(listText);
        phoenix.ui.toast(`Copied ${info.entries.length} paths`);
      },
    });
    sections.push({ type: "buttons", buttons: btns });

    if (previewState) {
      if (previewState.error) {
        sections.push({ type: "notice", variant: "danger", title: "Preview failed", text: previewState.error });
      } else if (!previewState.loading) {
        const pTitle = previewState.truncated
          ? `${previewState.entryName} (truncated)`
          : previewState.entryName;
        sections.push({
          type: "code",
          title: pTitle,
          text: previewState.text,
          monospace: true,
          highlight: true,
        });
      }
    }

    page.update?.({ title, sections });
  }

  function startLoad() {
    fetchZipDirectory(att)
      .then((parsed) => {
        info = parsed;
        setZipCache(key, { status: "ok", info: parsed, ts: Date.now() });
        renderPage();
      })
      .catch((err) => {
        loadError = String(err?.message ?? err);
        setZipCache(key, { status: "err", error: loadError, ts: Date.now() });
        renderPage();
      });
  }

  if (info) renderPage();
  else startLoad();
}

/* ---------------- Hook Registration ---------------- */
function onGw(names, fn) {
  for (const n of names) {
    const sig = phoenix.gateway[n];
    if (sig) {
      unsubs.push(phoenix.on(sig, fn));
      break;
    }
  }
}

onGw(["messageCreate", "MESSAGE_CREATE"], rememberMsg);
onGw(["messageUpdate", "MESSAGE_UPDATE"], rememberMsg);

accessory = phoenix.ui.addMessageAccessory({
  placement: "content",
  priority: 15,
  render(ctx) {
    if (!settings.enabled) return null;
    const msg = ctx?.message;
    if (msg) rememberMsg(msg);
    const zips = msg ? getZipAttachments(msg) : (ctx?.messageId ? (msgCache.get(String(ctx.messageId))?.attachments || []) : []);
    if (zips.length === 0) return null;
    return summaryForZips(zips, ctx?.messageId ? String(ctx.messageId) : "");
  },
});
unsubs.push(accessory);

if (typeof phoenix.ui?.addMessageAction === "function") {
  unsubs.push(phoenix.ui.addMessageAction({
    label: "Preview ZIP",
    icon: "File",
    priority: 15,
    visible(ctx) {
      if (!settings.enabled) return false;
      const msg = ctx?.message;
      if (msg) {
        rememberMsg(msg);
        return getZipAttachments(msg).length > 0;
      }
      const id = ctx?.messageId ? String(ctx.messageId) : "";
      return Boolean(id && msgCache.has(id));
    },
    async onPress(ctx) {
      const zips = await resolveZipAttachments(ctx);
      if (zips.length === 0) {
        phoenix.ui.toast("No .zip attachments found on this message");
        return;
      }
      let target = zips[0];
      if (zips.length > 1) {
        const idx = await phoenix.ui.choose({
          title: "Preview ZIP",
          message: "Select archive to inspect",
          options: zips.map((z) => `${z.filename} (${formatBytes(Number(z.size))})`),
        });
        if (typeof idx !== "number" || idx < 0 || idx >= zips.length) return;
        target = zips[idx];
      }
      openZipViewer(target);
    },
  }));
}

phoenix.onUnload(() => {
  alive = false;
  fetchQueue.length = 0;
  inFlight.clear();
  for (const u of unsubs) {
    try { if (typeof u === "function") u(); } catch (_) {}
  }
  unsubs.length = 0;
  msgCache.clear();
  zipCache.clear();
  accessory = null;
});
