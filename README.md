# Electric Camp

<p align="center">
  <img src="./img/img-2.png" alt="Configurazione del campo elettrostatico 3" width="820" />
</p>

Visualizzatore interattivo di campi elettrostatici statici in tempo reale su **Vulkan** e **C++20**.
Posiziona, sposta e combina cariche positive e negative per esplorare visivamente come cambia il campo risultante, osservando sia la mappa d'intensità su GPU sia le linee di campo orientate con frecce direzionali in stile Faraday.

> **Controlli rapidi**
> * **Click / Trascina sinistro:** inserisce una carica positiva (`+`) oppure aggancia e sposta una carica già presente.
> * **Click / Trascina destro:** inserisce una carica negativa (`-`) oppure aggancia e sposta una carica già presente.
> * **Rotella sopra una carica:** aumenta o diminuisce la carica di `1 C` per scatto; a `0 C` la particella diventa grigia e non genera campo.
> * **Cestino in basso a destra:** trascina una particella sopra l'icona per eliminarla; tieni premuto per 1,5 secondi per svuotare la scena.

### Distribuzione su Windows

Per creare l'eseguibile Release portatile:

```powershell
cmake -S . -B build
cmake --build build --config Release --target ElectricCamp
cmake --install build --config Release --prefix build\Portable
```

La cartella `Portable\` contiene un solo file, `ElectricCamp-Windows-x64.zip`, de-zippandolo si ottiene un exe con gli shader incorporati e il runtime C++ statico. Sul PC di destinazione non servono Visual Studio, CMake o il Vulkan SDK, ma è necessario un driver grafico con supporto Vulkan. L'eseguibile è x64.

### Cosa mostra
- **Mappa d'intensità su compute shader:** calcola in parallelo su GPU il contributo del campo per ogni pixel e lo proietta sullo schermo.
- **Linee di forza e frecce di Faraday:** traccia le linee tangenti al campo con frecce direzionali per leggere verso, densità e interazione tra cariche concordi e discordi.
- **Aggiornamento istantaneo:** ogni click o trascinamento ricalcola subito l'intera configurazione del campo senza interruzioni.

<p align="center">
  <img src="./img/img-0.png" alt="Configurazione del campo elettrostatico 1" width="820" />
</p>


<p align="center">
  <img src="./img/img-1.png" alt="Configurazione del campo elettrostatico 2" width="820" />
</p>

