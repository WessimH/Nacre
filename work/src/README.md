# Nacre 3.0

Instrument VST3 Windows x64 et script pour le Piano Roll de FL Studio.
Le code C++17 utilise le SDK VST3 de Steinberg, Win32 et GDI+.
Les scripts Nacre.pyscript et Nacre Drums.pyscript fonctionnent avec le module flpianoroll de FL Studio.

## Compilation

Prévoir Visual Studio Build Tools 2022 avec les outils C++ x64, un Windows SDK, Git et CMake 3.25 ou supérieur.
Dans un répertoire vide, placer ce dossier sous le nom src. Ouvrir un terminal dans son répertoire parent.

```powershell
git clone https://github.com/steinbergmedia/vst3sdk.git sdk
git -C sdk checkout 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96
git -C sdk submodule update --init base cmake pluginterfaces public.sdk
cmake -S src -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target Nacre NacreTest
```

Le build exécute le validateur Steinberg. Le dossier produit est
`build/VST3/Release/Nacre.vst3`. Garder la licence du SDK dans Contents/Resources
en cas de redistribution. L’installation automatique du SDK est désactivée.

## Tests

Dans le même répertoire parent, exécuter les deux commandes suivantes.
Les tests produisent dans le répertoire courant des fichiers de test,
des captures du plugin, quatre MIDI et un exemple audio. Utiliser un dossier
de travail dédié afin de ne pas remplacer de fichiers de même nom.

```powershell
python src/factory.py
.\build\bin\Release\NacreTest.exe (Resolve-Path .\build\VST3\Release\Nacre.vst3\Contents\x86_64-win\Nacre.vst3).Path
python src/test_script.py
python src/test_drums.py
```

NacreTest contrôle le chargement du binaire, l’éditeur hors écran, les clics,
la sauvegarde, la migration des projets, le son, les événements MIDI, le changement de mode, la lecture stéréo, le dépôt de WAV et la restauration des kits intégrés. Il teste 27 648 configurations.
Le test Python 3 simule l’API du Piano Roll, compare 384 phrases à celles
du moteur C++, vérifie les durées, les sélections et l’export MIDI.
Le test des drums contrôle les grilles, les exports séparés et la cohérence avec le script. Ces tests ne pilotent pas FL Studio.

## Structure

- Nacre.cpp gère le processeur, le son, la synchronisation et l’état.
- Music.h contient la génération, les réglages et l’écriture MIDI.
- Sampler.h décode les WAV, gère les kits et rend la batterie stéréo en temps réel ou en fichier 24 bits.
- factory.py produit les samples originaux des kits Cendre et Quartz. Les deux fichiers .nkit sont inclus. NacreTest reconstruit ces fichiers dans le dossier courant à partir des WAV et produit panel.bmp pour le MSI.
- Beat.h synthétise le kit et construit les grilles et les exports de percussion.
- Nacre Drums.pyscript reproduit les rythmes dans le Piano Roll de FL Studio.
- Resources.rc incorpore portrait.png dans le VST3. Le prompt ImageGen est dans portrait.txt.
- Canvas.h et Editor.h gèrent la grille, les contrôles et les exports.
- Nacre.pyscript contient les tables musicales et le moteur Python.
- Tables.h est généré par `python src/tables.py`. Il est déjà inclus.
  Après modification des tables dans les scripts, le régénérer avant de recompiler.

## Installateur

Après les tests, depuis le répertoire parent contenant panel.bmp, mettre les binaires de [WiX Toolset 3.14.1](https://github.com/wixtoolset/wix3/releases/tag/wix3141rtm) dans le dossier wix.

```powershell
.\wix\candle.exe -nologo -arch x64 -out Nacre.wixobj src\Nacre.wxs
.\wix\light.exe -nologo -ext WixUIExtension -cultures:fr-fr -out Nacre-3-x64.msi Nacre.wixobj
```

Le MSI contient le plugin, les trois kits intégrés et la licence du SDK. Il n’installe pas les scripts FL. La version construite ici est non signée. Pour une nouvelle version majeure, conserver l’UpgradeCode et changer le ProductCode et les versions dans Nacre.wxs, Resources.rc, Nacre.cpp, Canvas.h et CMakeLists.txt.

Le SDK n’est pas inclus dans le dossier source. Son avis de licence est joint.
