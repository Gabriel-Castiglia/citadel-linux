# Historial de cambios

[English](CHANGELOG.md) · **Español** · [日本語](CHANGELOG.ja.md)

## 1.4.3 — 2026-12-13

- Actualizaciones: el paquete descargado quedaba en la carpeta del usuario entre la última comprobación de su firma y
  `pkexec apt-get install`, así que otro programa del mismo usuario podía cambiarlo mientras se pedía la contraseña de
  administrador. Ahora pkexec corre un pequeño ayudante, `/usr/libexec/citadel/install-update`, que copia el paquete a una
  carpeta nueva bajo `/var/cache` que solo root puede escribir, comprueba en esa copia la firma del autor y que sea
  Citadel de exactamente la versión ofrecida, hace que apt-get instale la copia y la borra. Así no se instala ni un
  paquete cambiado mientras tanto ni uno más viejo, aunque también esté firmado; se rechaza con «El paquete no es
  Citadel … con la firma del autor.»

## 1.4.2 — 2026-11-30

- Documentación, guías e imágenes: las guías de usuario muestran ahora los subtítulos, las listas numeradas y la
  dirección de la versión para macOS; las imágenes muestran Ollama conectado y una memoria bien redactada sin necesitar
  Ollama; se completaron y corrigieron los README, la página de manual y los datos de AppStream.

## 1.4.1 — 2026-11-30

- Borrar una memoria dejaba los fines de línea de Windows de un índice de memorias editado a mano; ahora se escribe
  con fines de línea LF, igual que al guardar una memoria.

## 1.4.0 — 2026-11-30

La primera versión para Linux, con las funciones de Citadel 1.4.0 para Windows.

- **GTK 4**, en Wayland y en X11, hecho para cualquier escritorio (probado en Cinnamon y Weston); tema claro, oscuro o como el sistema (leído del portal de
  ajustes del escritorio, y seguido cuando cambia) y doce colores, que también colorean el ícono en las ventanas.
- **El chat como en Windows:** respuestas en streaming desde Ollama en Markdown, bloques de código con su propio botón
  Copiar, Razonar (con el razonamiento plegado sobre la respuesta, también para los modelos que lo escriben entre
  etiquetas `<think>`), Detener (Esc), adjuntos de texto leídos en su propia codificación, y la lista de modelos con los
  que no pueden razonar marcados.
- **Memorias:** `/save` redacta una memoria que se revisa antes de que la app la escriba y la vuelva a leer del disco;
  `/mem` carga una en la conversación; Ajustes las lista, las abre y las elimina.
- **Búsqueda** en todas las conversaciones, sin distinguir mayúsculas, tildes ni saltos de línea, con las palabras
  alrededor de cada coincidencia; **exportación a Markdown**, el mismo archivo que en Windows.
- **Ollama en otra computadora** por un túnel SSH hecho con el `ssh` del sistema, que termina con Citadel.
- **Conversaciones en el mismo formato JSON** que las versiones para Windows y macOS, en `~/.local/share/citadel`;
  ajustes y reglas en `~/.config/citadel`.
- **Actualizaciones:** el paquete propio de Citadel con la firma ECDSA del autor, comprobada al descargarlo y otra
  vez justo antes de `pkexec apt-get install`; el texto que se estaba escribiendo y la conversación abierta vuelven tras reiniciar.
- Paquete Debian, página de manual, guías de usuario en Word y PDF, y la interfaz, los README y las guías en inglés,
  español y japonés.
- No se trajo, porque Linux lo hace de otra manera: el programa de instalación y el MSI (los reemplaza el paquete
  Debian), la posición de la ventana (Wayland no deja que una ventana la elija; se guardan el tamaño y si estaba
  maximizada) y el ícono coloreado en la barra de tareas (el escritorio lo toma de la entrada del menú).
