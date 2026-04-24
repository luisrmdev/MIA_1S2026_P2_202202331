#!/bin/bash
# Script para iniciar el Frontend en una instancia de AWS
DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
cd "$DIR/frontend"

# Instalar dependencias si es necesario
if [ ! -d "node_modules" ]; then
    npm install
fi

echo "Iniciando Frontend en el puerto 5173..."
# Nota: En AWS, asegúrate de configurar VITE_API_BASE_URL en un archivo .env
npm run dev -- --host
