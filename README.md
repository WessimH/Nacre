# Nacre

Générateur de mélodies et de drums pour FL Studio, au format VST3 Windows x64. Pose une tonique, choisis une gamme et un mood, compare quatre phrases et glisse le MIDI sur le Piano Roll de ton instrument. Le mode Drums utilise cinq samples et exporte les pistes en WAV ou en MIDI.

## Utilisation

Le [guide du musicien](work/Guide-4.txt) décrit les deux modes, le transfert des notes et les scripts Piano Roll. La version 4.0.1 a été testée dans un hôte VST3 automatisé. Le premier cycle suit la vérification de bout en bout dans FL Studio.

## Construire et contribuer

Depuis le dossier work, suis les [instructions de compilation et de test](work/src/README.md). Le SDK VST3 est téléchargé séparément et sa révision est épinglée. Les échantillons des kits sont synthétisés par les outils du projet.

Pour contribuer, choisis une issue du cycle, crée une branche courte et ouvre une pull request avec la preuve du résultat. Consulte le [fonctionnement des cycles](docs/CYCLES.md).

## Licence

Le projet est distribué sous [licence MIT](LICENSE). Les composants du SDK VST3 conservent [leur attribution Steinberg](work/src/Steinberg-LICENSE.txt). Le portrait est une création générée pour Nacre dont la [provenance](work/src/portrait.txt) est documentée.
