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

## 2. Sistemas de Archivos EXT2 y EXT3

El sistema soporta dos versiones del sistema de archivos extendido, diferenciándose principalmente por la capacidad de recuperación de datos.

### EXT2 (Second Extended File System)

Es un sistema de archivos tradicional que organiza la información en grupos de bloques. Su estructura principal incluye el Superbloque, Bitmaps (de Inodos y Bloques), Tabla de Inodos y Bloques de Datos.

### EXT3 (Third Extended File System)

Representa una evolución sobre EXT2 al introducir **Journaling**. Esta característica permite registrar las operaciones pendientes en una bitácora antes de ser aplicadas al sistema de archivos real, minimizando la corrupción de datos ante cierres inesperados del sistema.

### Cálculo de Estructuras (n)

El número de inodos y bloques que se pueden crear en una partición se determina mediante la siguiente fórmula, donde `n` es el número de estructuras:

**Para EXT2:**
`n = (tamaño_particion - sizeof(Superblock)) / (1 + 3 + sizeof(Inode) + 3 * sizeof(Block))`

**Para EXT3:**
`n = (tamaño_particion - sizeof(Superblock)) / (1 + 3 + sizeof(Inode) + 3 * sizeof(Block) + sizeof(Journal))`

_Se multiplica por 3 el bitmap de bloques y los bloques debido a la reserva de espacio para bloques de carpetas, archivos y apuntadores._

## 3. Estructuras de Datos Internas

### Superbloque

Contiene los metadatos globales de la partición: conteo de estructuras, espacio libre, fecha de montaje y punteros a las áreas críticas (bitmaps, tabla de inodos y bloques).

### Journaling (Bitácora)

Estructura específica de EXT3 que almacena hasta 50 registros de operaciones (`Information`). Cada registro detalla:

- **Operación**: Tipo de comando ejecutado (mkdir, mkfile, etc.).
- **Ruta**: Ubicación del objeto afectado.
- **Contenido**: Datos o metadatos escritos.
- **Fecha**: Marca de tiempo de la transacción.

### Inodos

Representan la abstracción de un objeto en el sistema (archivo o directorio).

- **Atributos**: UID, GID, Tamaño, Fechas (Acceso, Creación, Modificación) y Permisos.
- **Punteros**: Posee 15 apuntadores:
  - 12 Directos: Apuntan directamente a bloques de datos.
  - 1 Indirecto Simple: Apunta a un bloque de apuntadores.
  - 1 Indirecto Doble.
  - 1 Indirecto Triple.

### Bloques de Datos (64 bytes)

- **FolderBlock**: Contiene un arreglo de 4 registros (`FolderContent`), cada uno con el nombre del objeto (12 bytes) y su número de inodo.
- **FileBlock**: Almacena el contenido crudo de los archivos.
- **PointerBlock**: Bloque técnico que almacena 16 punteros enteros hacia otros bloques.

## 4. Comandos Implementados

| Comando  | Descripción                                                             |
| -------- | ----------------------------------------------------------------------- |
| `mkdisk` | Crea el archivo binario `.mia` y lo llena con el carácter `\0`.         |
| `fdisk`  | Gestiona particiones (P, E, L) y permite añadir/quitar espacio.         |
| `mount`  | Carga la partición en memoria RAM para su manipulación.                 |
| `mkfs`   | Inicializa las estructuras EXT2/EXT3 y crea el archivo `users.txt`.     |
| `mkdir`  | Crea directorios; utiliza bloques de carpetas e inodos tipo '0'.        |
| `mkfile` | Crea archivos; utiliza bloques de archivos e inodos tipo '1'.           |
| `rep`    | Genera gráficos en Graphviz leyendo las estructuras binarias del disco. |

## 5. Proceso de Despliegue en AWS

### Backend (EC2)

1. Lanzar instancia Ubuntu con Security Group permitiendo el puerto **8080**.
2. Instalar dependencias: `sudo apt install g++ cmake graphviz`.
3. Compilar: `g++ -std=c++17 src/*.cpp -Iinclude -pthread -o diskfs`.
4. Ejecutar con persistencia: `nohup ./diskfs > logs.txt 2>&1 &`.

### Frontend (S3)

1. Definir `VITE_API_BASE_URL` en el entorno apuntando a la IP de la EC2.
2. Ejecutar `npm run build` para generar archivos estáticos optimizados.
3. Cargar el contenido de `dist/` al Bucket S3.
4. Habilitar **Static Website Hosting** y aplicar política de acceso público (`GetObject`).
