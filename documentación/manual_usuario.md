# Manual de Usuario - ExtreamFS

## Introducción
ExtreamFS es una herramienta web para la gestión y visualización de sistemas de archivos simulados. Permite a los usuarios interactuar con discos virtuales mediante una terminal y explorar su contenido de forma gráfica.

## Interfaz de Usuario

### 1. Terminal (Página Principal)
La terminal permite ejecutar comandos de administración de discos y archivos. 
- Escriba el comando en el prompt inferior y presione **Enter** o el botón de enviar.
- Use el botón **Script** para cargar y ejecutar archivos `.mia`.
- El botón **Limpiar** vacía la salida de la consola.

### 2. Inicio de Sesión
Para realizar operaciones dentro de un sistema de archivos (como crear carpetas o archivos), debe iniciar sesión:
- Ingrese el usuario, contraseña y el ID de la partición montada.
- Una vez autenticado, se habilitará el acceso al explorador.

### 3. Explorador de Archivos
Permite la visualización jerárquica de la partición activa.
- **Navegación**: Haga clic en las carpetas para entrar en ellas. Use el botón de nivel superior para regresar.
- **Visualización**: Al hacer clic en un archivo, se mostrará su contenido en un panel lateral o modal.
- **Bitácora (Journaling)**: Si la partición es EXT3, puede consultar el historial de operaciones en la pestaña correspondiente.

### 4. Reportes
Generación de representaciones visuales del sistema:
- Seleccione el tipo de reporte deseado.
- El sistema generará una imagen (PNG) que muestra la estructura interna (MBR, Inodos, Bloques, etc.).
- Use el botón **Refrescar** para actualizar la lista de reportes generados.

## Flujo de Trabajo Recomendado
1. Crear un disco con `mkdisk`.
2. Crear una partición primaria con `fdisk`.
3. Montar la partición con `mount`.
4. Formatear la partición con `mkfs`.
5. Iniciar sesión y comenzar a navegar en el explorador.
