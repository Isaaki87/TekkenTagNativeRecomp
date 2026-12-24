using System;
using System.Collections.Generic;
using System.Linq;

namespace PunoLauncher {
 public static class Product { public const string Version="0.3.2",Channel=""; }
 // Sitio reservado para IronCheats, IronMenu e IronUpdater. IronMenu vive dentro del juego: aqui no tiene pagina. Cada modulo declara si ya existe; la interfaz solo muestra los
 // que existen, asi que reservar uno no crea ningun control. Para activarlo basta con Ready=true y su pagina en Shell.
 public sealed class Module {
  public string Id;       // clave de los textos y de la pagina
  public bool Ready;
  public string Prefix;   // prefijo de sus variables hacia el motor
 }
 public static class Modules {
  public static readonly Module[] All={
   new Module{Id="ironcheats",Ready=true,Prefix="PS2_IRONCHEATS"},   // menu definitivo (ACABADO F2)
   new Module{Id="ironmenu",Ready=true,Prefix="PS2_IRONMENU"},       // menu dentro del juego (ACABADO F3)
   new Module{Id="ironupdater",Ready=true,Prefix=null}               // actualizaciones, en "Acerca de" (ACABADO F4)
  };
  public static bool Ready(string id){return All.Any(m=>m.Id==id&&m.Ready);}
 }
}
