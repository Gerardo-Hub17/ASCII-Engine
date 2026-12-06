#!/bin/sh
# Convierte la carpeta assets/ en un .cpp:  sh tools/embed.sh assets salida.cpp
set -eu
dir="$1"
out="$2"
n=0
table=""
{
    echo '// Generado por tools/embed.sh. No editar.'
    echo '#include "assets/EmbeddedFileSystem.hpp"'
    for f in $(cd "$dir" && find . -type f | sed 's|^\./||' | LC_ALL=C sort); do
        echo "static const unsigned char file_$n[] = {"
        od -An -v -tu1 "$dir/$f" | sed 's/[0-9][0-9]*/&,/g'
        echo "0};"
        size=$(wc -c < "$dir/$f" | tr -d ' ')
        table="$table    {\"$f\", file_$n, $size},
"
        n=$((n + 1))
    done
    echo 'extern const ASCIIEngine::EmbeddedFile gEmbeddedFiles[] = {'
    printf '%s' "$table"
    echo '};'
    echo "extern const unsigned int gEmbeddedFileCount = $n;"
} > "$out"
