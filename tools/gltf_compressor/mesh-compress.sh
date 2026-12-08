#!/usr/bin/env bash
# mesh-compress.sh — пакетное сжатие glTF/GLB: геометрия через meshopt, текстуры в UASTC KTX2.
#
#   ./mesh-compress.sh [опции] <папка-с-моделями> [папка-результата]
#
# Рекурсивно обходит *.glb и *.gltf, каждую модель прогоняет через gltfpack (лежит в bin/<платформа>/)
# и кладёт <имя>.glb в папку результата с той же структурой подпапок. Исходники не меняются.
# Платформы: macOS arm64, Linux x86_64. Сторонних зависимостей нет (bash, coreutils, find, xargs).

set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SELF="$HERE/$(basename "${BASH_SOURCE[0]}")"

usage() {
  cat <<'EOF'
Использование: mesh-compress.sh [опции] <папка-с-моделями> [папка-результата]

  папка-результата  по умолчанию <папка-с-моделями>.packed рядом с исходной

Опции:
  -j N             число моделей параллельно (по умолчанию — число ядер)
  -q N             качество текстур UASTC 1..10 (gltfpack -tq, по умолчанию 8)
  -l N             ограничить сторону текстуры N пикселями (gltfpack -tl)
  --keep-attrs     модель без текстуры в файле (текстура — общий атлас): gltfpack -kv -vtf
  --no-textures    не трогать текстуры, сжать только геометрию
  --no-mips        не оставлять мипмапы в текстурах (по умолчанию они есть); нужен python3
  --repack         пережимать и уже сжатые meshopt файлы (по умолчанию они копируются как есть)
  --force          пересоздать результат, даже если он новее исходника
  --report FILE    CSV-отчёт (по умолчанию <папка-результата>.report.csv)
  --extra "ARGS"   дополнительные ключи gltfpack (без пробелов внутри значений)
  -h, --help       эта справка

Ключи, которые SDK не читает (-cz, -ce khr, -mi, -tw), здесь не используются; в --extra их не передавайте
(docs/reference/model-export.md).
EOF
}

# ---------- платформа и бинарь ----------

platform() {
  case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) echo macos-arm64 ;;
    Linux-x86_64) echo linux-x64 ;;
    *) echo "" ;;
  esac
}

sha256_of() {
  if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
  else shasum -a 256 "$1" | cut -d' ' -f1; fi
}

resolve_gltfpack() {
  if [ -n "${GLTFPACK:-}" ]; then echo "$GLTFPACK"; return 0; fi
  local plat bin want got
  plat="$(platform)"
  if [ -z "$plat" ]; then
    echo "Платформа $(uname -s)-$(uname -m) не поддерживается (есть macos-arm64 и linux-x64); задайте GLTFPACK=/путь/к/gltfpack" >&2
    return 1
  fi
  bin="$HERE/bin/$plat/gltfpack"
  if [ ! -x "$bin" ]; then
    echo "Нет $bin (или он не исполняемый: chmod +x)" >&2
    return 1
  fi
  want="$(awk -v p="bin/$plat/gltfpack" '$2 == p { print $1 }' "$HERE/bin/SHA256SUMS" 2>/dev/null)"
  got="$(sha256_of "$bin")"
  if [ -n "$want" ] && [ "$want" != "$got" ]; then
    echo "Контрольная сумма $bin не совпадает с bin/SHA256SUMS (ожидалась $want, получена $got)" >&2
    return 1
  fi
  # macOS: бинарь, скачанный браузером или присланный архивом, может быть в карантине.
  if [ "$(uname -s)" = Darwin ]; then xattr -d com.apple.quarantine "$bin" 2>/dev/null || true; fi
  echo "$bin"
}

cpu_count() { getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2; }

file_size() { wc -c <"$1" | tr -d ' '; }

# ---------- рабочий процесс: одна модель ----------

worker() {
  local in="$1" rel base out size_in size_out tmp log msg
  rel="${in#"$MC_IN"/}"
  base="${rel%.*}"
  out="$MC_OUT/$base.glb"
  size_in="$(file_size "$in")"

  record() { # статус, размер результата, сообщение
    printf '%s\t%s\t%s\t%s\t%s\n' "$1" "$rel" "$size_in" "$2" "$3" >"$(mktemp "$MC_RES/r.XXXXXX")"
  }

  mkdir -p "$(dirname "$out")"

  if [ -z "$MC_FORCE" ] && [ -e "$out" ] && [ ! "$in" -nt "$out" ]; then
    record skip-uptodate "$(file_size "$out")" "результат не старше исходника"
    return
  fi

  if [ -z "$MC_REPACK" ] && LC_ALL=C grep -aqF EXT_meshopt_compression "$in"; then
    case "$in" in
      *.glb | *.GLB)
        tmp="$out.tmp.$$"
        cp "$in" "$tmp" && mv -f "$tmp" "$out"
        record copied-packed "$size_in" "уже сжат meshopt, скопирован как есть (--repack — пережать)"
        ;;
      *) record skip-packed 0 ".gltf уже сжат meshopt, пропущен (--repack — пережать)" ;;
    esac
    return
  fi

  log="$(mktemp "$MC_RES/log.XXXXXX")"
  tmp="$out.tmp.$$.glb"
  # shellcheck disable=SC2086 # MC_ARGS — список ключей, разбиение по пробелам задумано
  if "$MC_GLTFPACK" -i "$in" -o "$tmp" $MC_ARGS >"$log" 2>&1 &&
    { [ -z "$MC_NOMIPS" ] || {
        python3 -I "$MC_STRIP" "$tmp" "$tmp.nomips" >>"$log" 2>&1 && mv -f "$tmp.nomips" "$tmp"
      }; }; then
    mv -f "$tmp" "$out"
    size_out="$(file_size "$out")"
    msg="$(grep -iE '^warning' "$log" | head -1)"
    record ok "$size_out" "$msg"
  else
    rm -f "$tmp" "$tmp.nomips"
    msg="$(grep -iE 'error' "$log" | head -1)"
    [ -z "$msg" ] && msg="$(tail -1 "$log")"
    record fail 0 "$msg"
  fi
}

if [ "${1:-}" = "--worker" ]; then
  worker "$2"
  exit 0
fi

# ---------- разбор аргументов ----------

JOBS="$(cpu_count)"
QUALITY=8
LIMIT=""
KEEP_ATTRS=""
NO_TEXTURES=""
NO_MIPS=""
REPACK=""
FORCE=""
REPORT=""
EXTRA=""
POS=()

while [ $# -gt 0 ]; do
  case "$1" in
    -j) JOBS="${2:?-j требует число}"; shift 2 ;;
    -q) QUALITY="${2:?-q требует число}"; shift 2 ;;
    -l) LIMIT="${2:?-l требует число}"; shift 2 ;;
    --keep-attrs) KEEP_ATTRS=1; shift ;;
    --no-textures) NO_TEXTURES=1; shift ;;
    --no-mips) NO_MIPS=1; shift ;;
    --repack) REPACK=1; shift ;;
    --force) FORCE=1; shift ;;
    --report) REPORT="${2:?--report требует путь}"; shift 2 ;;
    --extra) EXTRA="${2:?--extra требует строку}"; shift 2 ;;
    -h | --help) usage; exit 0 ;;
    -*) echo "Неизвестная опция: $1" >&2; usage >&2; exit 2 ;;
    *) POS+=("$1"); shift ;;
  esac
done

if [ "${#POS[@]}" -lt 1 ] || [ "${#POS[@]}" -gt 2 ]; then usage >&2; exit 2; fi
case "$JOBS" in '' | *[!0-9]* | 0) echo "-j: нужно положительное число" >&2; exit 2 ;; esac
case "$QUALITY" in '' | *[!0-9]*) echo "-q: нужно число 1..10" >&2; exit 2 ;; esac
if [ "$QUALITY" -lt 1 ] || [ "$QUALITY" -gt 10 ]; then echo "-q: нужно число 1..10" >&2; exit 2; fi

if [ ! -d "${POS[0]}" ]; then echo "Нет папки: ${POS[0]}" >&2; exit 2; fi
IN="$(cd "${POS[0]}" && pwd)"
OUT_ARG="${POS[1]:-${IN}.packed}"
mkdir -p "$OUT_ARG" || exit 2
OUT="$(cd "$OUT_ARG" && pwd)"
if [ "$IN" = "$OUT" ]; then echo "Папка результата должна отличаться от папки с моделями" >&2; exit 2; fi
case "$OUT/" in "$IN"/*) echo "Папка результата не должна лежать внутри папки с моделями" >&2; exit 2 ;; esac
[ -z "$REPORT" ] && REPORT="$OUT.report.csv"

if [ -n "$NO_MIPS" ]; then
  if [ -n "$NO_TEXTURES" ]; then echo "--no-mips не сочетается с --no-textures (текстуры не перекодируются)" >&2; exit 2; fi
  if ! command -v python3 >/dev/null 2>&1; then echo "--no-mips требует python3" >&2; exit 1; fi
fi

GLTFPACK_BIN="$(resolve_gltfpack)" || exit 1

# Потоки кодирования текстур внутри одного gltfpack: ядра делятся между параллельными моделями.
THREADS=$(( $(cpu_count) / JOBS ))
[ "$THREADS" -lt 1 ] && THREADS=1

ARGS="-cc"
if [ -z "$NO_TEXTURES" ]; then
  ARGS="$ARGS -tc -tu -tq $QUALITY -tj $THREADS"
  [ -n "$LIMIT" ] && ARGS="$ARGS -tl $LIMIT"
fi
[ -n "$KEEP_ATTRS" ] && ARGS="$ARGS -kv -vtf"
[ -n "$EXTRA" ] && ARGS="$ARGS $EXTRA"

RES="$(mktemp -d "${TMPDIR:-/tmp}/mesh-compress.XXXXXX")"
trap 'rm -rf "$RES"; find "$OUT" -name "*.glb.tmp.*" -delete 2>/dev/null' EXIT
trap 'exit 130' INT TERM

export MC_IN="$IN" MC_OUT="$OUT" MC_RES="$RES" MC_GLTFPACK="$GLTFPACK_BIN" MC_ARGS="$ARGS"
export MC_FORCE="$FORCE" MC_REPACK="$REPACK" MC_NOMIPS="$NO_MIPS" MC_STRIP="$HERE/lib/strip_mips.py"

TOTAL="$(find "$IN" -type f \( -iname '*.glb' -o -iname '*.gltf' \) | wc -l | tr -d ' ')"
echo "gltfpack:  $("$GLTFPACK_BIN" -h 2>&1 | head -1) ($GLTFPACK_BIN)"
echo "ключи:     $ARGS"
echo "вход:      $IN ($TOTAL файлов)"
echo "результат: $OUT"
echo "параллельно: $JOBS"
[ "$TOTAL" -eq 0 ] && { echo "Моделей не найдено"; exit 0; }

find "$IN" -type f \( -iname '*.glb' -o -iname '*.gltf' \) -print0 | sort -z |
  xargs -0 -n1 -P "$JOBS" "$SELF" --worker

# ---------- отчёт ----------

{
  echo "status,file,bytes_in,bytes_out,message"
  cat "$RES"/r.* 2>/dev/null | sort -t$'\t' -k2 |
    awk -F'\t' '{ gsub(/"/, "\"\"", $5); printf "%s,\"%s\",%s,%s,\"%s\"\n", $1, $2, $3, $4, $5 }'
} >"$REPORT"

cat "$RES"/r.* 2>/dev/null | awk -F'\t' '
  { n[$1]++; if ($1 == "ok") { a += $3; b += $4 } }
  $1 == "fail" { fails = fails sprintf("  %s: %s\n", $2, $5) }
  END {
    printf "\nитого: ok=%d  пропущено(актуально)=%d  скопировано(уже сжаты)=%d  пропущено(.gltf)=%d  ошибок=%d\n",
      n["ok"], n["skip-uptodate"], n["copied-packed"], n["skip-packed"], n["fail"]
    if (a > 0) printf "сжатые в этом запуске: %.1f МБ -> %.1f МБ (%.0f%%)\n", a / 1048576, b / 1048576, 100 * b / a
    if (fails != "") printf "\nошибки:\n%s", fails
  }'
echo "отчёт: $REPORT"

if grep -q '^fail,' "$REPORT"; then exit 1; fi
exit 0
