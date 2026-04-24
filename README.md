# Proyecto2 - 202202331

Sistema de gestión de archivos simulado con soporte para estructuras EXT2 y EXT3. El proyecto integra un núcleo en C++ expuesto mediante una API REST y una interfaz gráfica moderna desarrollada en React.

## Arquitectura

El sistema opera en una arquitectura distribuida desplegada en AWS:

```mermaid
graph LR
    User((Usuario)) --> Frontend[Frontend - AWS S3]
    Frontend --> Backend[Backend - AWS EC2]
    Backend --> Storage[(Almacenamiento Local)]
```

- **Frontend**: Alojado en un bucket de Amazon S3 como sitio estático.
- **Backend**: Servidor C++ ejecutándose en una instancia EC2 (Ubuntu).
- **Comunicación**: Peticiones HTTP/JSON via puerto 8080.

## Despliegue en la Nube

- **Frontend (S3)**: http://mia-proyecto2-frontend-202202331.s3-website-us-east-1.amazonaws.com
- **Backend (EC2)**: http://54.166.56.124:8080

## Características Principales

- **Simulación de Discos**: Creación, particionamiento (Primarias, Extendidas, Lógicas) y formateo de discos virtuales.
- **Sistemas de Archivos**: Implementación de estructuras EXT2 y EXT3.
- **Journaling**: Registro de operaciones para recuperación ante fallos en particiones EXT3.
- **Explorador Visual**: Navegación jerárquica de archivos, carpetas y visualización de contenido.
- **Terminal Integrada**: Consola web para la ejecución de comandos avanzados.
- **Reportes**: Generación de diagramas de estructuras mediante Graphviz (MBR, Inodos, Bloques, Journaling, etc.).

## Instalación Rápida

### Backend (Local)

```bash
cd backend
mkdir build && cd build
cmake ..
make
./diskfs
```

### Frontend (Local)

```bash
cd frontend
npm install
npm run dev
```
