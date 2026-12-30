# Mods

*[Italiano più sotto](#mod)*

PlanetPort can load mods that replace or add the game's files. Mods are made by others: PlanetPort ships none.

## Where they go

One folder per mod, in `mods`, next to `settings.ini`:

```
<save folder>/0004000000183600/
  settings.ini
  mods/
    my-mod/
      romfs/<path as in the game>
```

Mods packed for Luma3DS or for emulators work as they are: `my-mod/0004000000183600/romfs/...` and
`my-mod/luma/titles/0004000000183600/romfs/...` are accepted too.

## Turning them on

A mod in the folder is on. To turn it off, add a line to `settings.ini` with the folder's name, then restart the game:

```
mod.my-mod=0
```

Remove the line to turn it on again.

## From Recomp Launcher

The game's page has a Mods tab with the mods on GameBanana: they are installed into the same `mods` folder. Not yet
tried, and how Recomp Launcher turns a mod off is not verified.

## Rules and limits

- If two mods change the same file, the last one in alphabetical order wins; the log says so.
- Files may be larger than the originals, or new. The game still has the 3DS's memory: a much larger file may make it
  stop. All the new tables must end within 4 GB.
- `code.ips`, `code.bps`, `code.bin`, `exheader.bin` and `romfs_ext` cannot work: the game is recompiled, so its code
  cannot be patched. The rest of such a mod is still applied, and may not work without that part.
- Links that lead outside the mod's folder are ignored.
- Mods for the other regions of the game may use files this copy does not have.
- Tested with made-up files only, **not yet with the game**.

---

# Mod

PlanetPort può caricare mod che sostituiscono o aggiungono file del gioco. Le mod le fanno altri: PlanetPort non ne
contiene.

## Dove si mettono

Una cartella per mod, in `mods`, accanto a `settings.ini`:

```
<cartella dei salvataggi>/0004000000183600/
  settings.ini
  mods/
    la-mia-mod/
      romfs/<percorso come nel gioco>
```

Le mod preparate per Luma3DS o per gli emulatori vanno bene così come sono: valgono anche
`la-mia-mod/0004000000183600/romfs/...` e `la-mia-mod/luma/titles/0004000000183600/romfs/...`.

## Accenderle

Una mod nella cartella è accesa. Per spegnerla aggiungi a `settings.ini` una riga con il nome della cartella e riavvia il
gioco:

```
mod.la-mia-mod=0
```

Togli la riga per riaccenderla.

## Da Recomp Launcher

La pagina del gioco ha una scheda Mods con le mod di GameBanana: si installano nella stessa cartella `mods`. Non ancora
provato, e non è verificato come Recomp Launcher spegne una mod.

## Regole e limiti

- Se due mod cambiano lo stesso file, vince l'ultima in ordine alfabetico; il log lo scrive.
- I file possono essere più grandi degli originali, o nuovi. Il gioco ha però la memoria del 3DS: un file molto più
  grande può fermarlo. Le tabelle nuove devono finire entro 4 GB.
- `code.ips`, `code.bps`, `code.bin`, `exheader.bin` e `romfs_ext` non possono funzionare: il gioco è ricompilato, il
  suo codice non si modifica. Il resto della mod viene applicato, ma senza quella parte può non funzionare.
- I collegamenti che portano fuori dalla cartella della mod sono ignorati.
- Le mod per le altre regioni del gioco possono usare file che questa copia non ha.
- Provato solo con file inventati, **non ancora con il gioco**.
