#!/bin/bash
# Script para iniciar el Backend en una instancia de AWS
DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
cd "$DIR/backend"

# Compilar si no existe el ejecutable
if [ ! -f "diskfs" ]; then
    g++ -std=c++17 src/*.cpp -Iinclude -pthread -o diskfs
fi

# Limpiar instancias previas
EXISTING=$(pgrep -f '\./diskfs' 2>/dev/null)
if [ -n "$EXISTING" ]; then
    kill -9 $EXISTING 2>/dev/null
fi

echo "Iniciando Backend en el puerto 8080..."
./diskfs
