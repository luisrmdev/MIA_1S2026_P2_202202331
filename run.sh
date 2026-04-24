#!/bin/bash

# Detect current directory
DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"

echo "======================================="
echo "    Starting C++Disk-2.0 System        "
echo "======================================="

# Step 1: Start Backend
echo "[1/2] Starting C++ Backend REST API on port 8080..."
cd "$DIR/backend"

# Build if executable doesn't exist
if [ ! -f "diskfs" ]; then
    echo "Executable 'diskfs' not found. Compiling now..."
    if command -v cmake &> /dev/null; then
        mkdir -p build && cd build && cmake .. && make
        cd ..
        cp build/diskfs .
    else
        echo "CMake not found, falling back to g++..."
        g++ -std=c++17 src/*.cpp -Iinclude -pthread -o diskfs
    fi
fi

# ─── SINGLETON GUARD ──────────────────────────────────────────────────────────
# httplib usa SO_REUSEPORT, lo que permite múltiples procesos en el mismo
# puerto 8080. El kernel distribuye los requests entre ellos (round-robin),
# causando que mount y mkfs lleguen a instancias distintas con RAM aislada.
# SOLUCIÓN: matar TODOS los procesos diskfs existentes antes de arrancar uno nuevo.
EXISTING=$(pgrep -f '\./diskfs' 2>/dev/null)
if [ -n "$EXISTING" ]; then
    echo "ADVERTENCIA: Se detectaron instancias previas de diskfs ($EXISTING). Terminándolas..."
    kill -9 $EXISTING 2>/dev/null
    sleep 0.5
    echo "Instancias previas terminadas."
fi
# ─────────────────────────────────────────────────────────────────────────────

# Run backend as THE ONLY instance
./diskfs &
BACKEND_PID=$!
echo "Backend iniciado (PID único: $BACKEND_PID)"

# Wait a second to ensure backend is up
sleep 1

# Step 2: Start Frontend
echo "[2/2] Starting React Frontend on port 5173..."
cd "$DIR/frontend"

# Check if node_modules exists, run install if not
if [ ! -d "node_modules" ]; then
    echo "Installing frontend dependencies..."
    npm install
fi

# Run frontend in foreground (so the user sees the terminal output)
echo "Frontend server is starting... (Press Ctrl+C to stop both servers)"
npm run dev &
FRONTEND_PID=$!

# Trap Ctrl+C (SIGINT) to kill both processes
trap "echo -e '\nStopping servers...'; kill $BACKEND_PID; kill $FRONTEND_PID; exit 0" SIGINT

# Wait for frontend process
wait $FRONTEND_PID
