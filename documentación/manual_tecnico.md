# Manual Técnico

## 1. Arquitectura del Sistema

La solución se basa en una arquitectura de dos capas desacopladas, facilitando el escalamiento y la independencia de componentes.

### Componentes

- **Backend (C++)**: Núcleo del sistema encargado de la manipulación binaria de archivos de disco. Utiliza `httplib` para exponer servicios REST. Se despliega en una instancia **EC2 (Ubuntu 24.04)**.
- **Frontend (React)**: Interfaz de usuario que consume la API. Gestiona el estado de la sesión, la navegación visual y la terminal de comandos. Se despliega en un **Bucket S3** configurado para hosting estático.

```mermaid
flowchart TD
    subgraph AWS_Cloud
        S3[Amazon S3 Bucket - Frontend Static Files]
        EC2[Amazon EC2 Instance - C++ Backend Server]
    end

    Browser[Navegador del Usuario] -- "HTTP/JS" --> S3
    Browser -- "API REST (JSON)" --> EC2
    EC2 -- "Read/Write" --> Disks[(Archivos .mia - Discos)]
```

## 2. Estructuras de Datos

### Superbloque

Estructura base de la partición que contiene metadatos sobre el sistema de archivos (conteo de inodos, bloques, punteros a inicios de bitmaps).

### Journaling (EXT3)

Implementado como una estructura circular de 50 entradas (`Journal`). Cada entrada (`Information`) registra la operación realizada, la ruta afectada, el contenido y la marca de tiempo, permitiendo la reconstrucción del estado ante cierres inesperados.

### Inodos y Bloques

- **Inodos**: Representan archivos o carpetas. Contienen punteros a 15 bloques (12 directos, 1 indirecto simple, 1 indirecto doble, 1 indirecto triple).
- **Bloques**:
  - `FolderBlock`: Almacena hasta 4 registros de archivos/carpetas.
  - `FileBlock`: Almacena contenido de texto (hasta 64 caracteres por bloque).
  - `PointerBlock`: Bloque de redirección para punteros indirectos.

## 3. Comandos Implementados

| Comando  | Parámetros Principales                  | Descripción                                             |
| -------- | --------------------------------------- | ------------------------------------------------------- |
| `mkdisk` | `size`, `path`, `fit`                   | Crea un archivo binario que simula un disco físico.     |
| `fdisk`  | `type`, `size`, `name`, `add`, `delete` | Gestiona particiones dentro de un disco.                |
| `mount`  | `path`, `name`                          | Monta una partición y le asigna un ID único.            |
| `mkfs`   | `id`, `type`, `fs`                      | Formatea una partición con EXT2 o EXT3.                 |
| `login`  | `user`, `pass`, `id`                    | Inicia sesión en una partición específica.              |
| `mkdir`  | `path`, `p`                             | Crea directorios (soporta creación recursiva).          |
| `mkfile` | `path`, `size`, `cont`                  | Crea archivos con contenido específico o generado.      |
| `rep`    | `name`, `path`, `id`                    | Genera reportes visuales (Graphviz) de las estructuras. |

## 4. Proceso de Despliegue en AWS

### Backend (EC2)

1. Lanzar instancia Ubuntu con Security Group permitiendo el puerto **8080**.
2. Instalar herramientas: `sudo apt install g++ cmake graphviz`.
3. Clonar código y compilar: `g++ -std=c++17 src/*.cpp -Iinclude -pthread -o diskfs`.
4. Ejecutar en segundo plano: `nohup ./diskfs > logs.txt 2>&1 &`.

### Frontend (S3)

1. Configurar la URL del backend en el archivo `.env` (`VITE_API_BASE_URL`).
2. Generar compilación de producción: `npm run build`.
3. Subir el contenido de `dist/` al bucket de S3.
4. Habilitar **Static Website Hosting** y configurar política de acceso público.
