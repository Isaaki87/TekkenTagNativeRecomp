// SPDX-License-Identifier: MIT
using System;
using System.Collections.Generic;

namespace IronUpdater {
 public static class Texts {
  static readonly Dictionary<string,string[]> All=new Dictionary<string,string[]>{
   {"title",new[]{"Actualización","Update"}},{"checking",new[]{"Buscando una versión nueva…","Looking for a new version…"}},
   {"none",new[]{"Ya tienes la última versión","You have the latest version"}},{"found",new[]{"Nueva versión disponible","New version available"}},
   {"installed",new[]{"Instalada","Installed"}},{"new",new[]{"Nueva","New"}},{"download",new[]{"Descarga","Download"}},{"news",new[]{"Novedades","What's new"}},{"noNews",new[]{"Esta versión no incluye notas.","This version has no notes."}},
   {"update",new[]{"Actualizar","Update"}},{"cancel",new[]{"Cancelar","Cancel"}},{"close",new[]{"Cerrar","Close"}},{"retry",new[]{"Reintentar","Try again"}},{"open",new[]{"Abrir el launcher","Open the launcher"}},
   {"downloading",new[]{"Descargando","Downloading"}},{"unpacking",new[]{"Comprobando el paquete","Checking the package"}},{"installing",new[]{"Instalando","Installing"}},{"dontClose",new[]{"No apagues el equipo.","Do not turn off your computer."}},
   {"safe",new[]{"Tus partidas, ajustes, controles y copias de seguridad no se tocan.","Your saves, settings, controls and backups are not touched."}},{"done",new[]{"Actualización terminada","Update finished"}},{"opening",new[]{"Abriendo el launcher…","Opening the launcher…"}},
   {"waiting",new[]{"Esperando a que se cierre el launcher…","Waiting for the launcher to close…"}},{"recovering",new[]{"Recuperando la versión anterior","Restoring the previous version"}},{"recovered",new[]{"La actualización no llegó a terminar. Se ha recuperado la versión","The update did not finish. Restored version"}},
   {"failed",new[]{"No se ha podido actualizar","The update could not be completed"}},{"same",new[]{"Sigues con la versión que tenías.","You still have the version you had."}},
   {"offline",new[]{"No hay conexión con GitHub. Comprueba tu conexión a Internet.","Cannot reach GitHub. Check your Internet connection."}},{"interrupted",new[]{"La descarga se ha cortado.","The download was interrupted."}},{"limited",new[]{"GitHub ha limitado las consultas por ahora. Prueba dentro de una hora.","GitHub is limiting requests for now. Try again in an hour."}},
   {"server",new[]{"GitHub no ha dado una respuesta válida. Prueba más tarde.","GitHub did not give a valid answer. Try again later."}},{"notOfficial",new[]{"La descarga no viene del repositorio oficial. Se ha rechazado.","The download does not come from the official repository. It was rejected."}},
   {"badSize",new[]{"El tamaño de la descarga no es el anunciado. Se ha rechazado.","The download is not the announced size. It was rejected."}},{"badHash",new[]{"La descarga está dañada: su huella SHA-256 no coincide. Se ha borrado.","The download is damaged: its SHA-256 does not match. It was deleted."}},
   {"badManifest",new[]{"El manifiesto de la publicación no es válido.","The release manifest is not valid."}},{"badZip",new[]{"El contenido del paquete no es válido. Se ha rechazado.","The package content is not valid. It was rejected."}},{"badVersion",new[]{"El paquete no corresponde a la versión anunciada. Se ha rechazado.","The package is not the announced version. It was rejected."}},
   {"inUse",new[]{"Hay archivos en uso. Cierra el juego y el launcher y reintenta.","Some files are in use. Close the game and the launcher, then try again."}},{"noWrite",new[]{"No se puede escribir en la carpeta del juego.","The game folder cannot be written to."}},{"noSpace",new[]{"No hay espacio suficiente en el disco o no se puede escribir en él.","Not enough disk space, or the disk cannot be written to."}},
   {"links",new[]{"La carpeta del juego contiene enlaces a otro sitio. Actualiza a mano.","The game folder contains links to another place. Update manually."}},{"installFailed",new[]{"La instalación ha fallado y se ha recuperado la versión anterior.","The installation failed and the previous version was restored."}},
   {"recoverFailed",new[]{"No se ha podido recuperar la versión anterior. Reinicia el equipo y vuelve a abrir el launcher. Tus partidas no se han tocado.","The previous version could not be restored. Restart your computer and open the launcher again. Your saves were not touched."}},{"recoverFirst",new[]{"Hay una actualización anterior sin terminar.","An earlier update is unfinished."}},
   {"noTarget",new[]{"No se encuentra la instalación del juego.","The game installation was not found."}},{"canceled",new[]{"Actualización cancelada.","Update canceled."}},{"unknown",new[]{"Ha ocurrido un error inesperado.","An unexpected error occurred."}},{"busy",new[]{"Ya hay una actualización en marcha.","An update is already running."}}};
  public static string Lang="en";public static IEnumerable<string> Keys{get{return All.Keys;}}
  public static string T(string k){return All[k][Lang=="es"?0:1];}
  public static string Of(Exception x){var u=x as UpdateException;return T(u!=null&&All.ContainsKey(u.Key)?u.Key:"unknown");}
 }
}
