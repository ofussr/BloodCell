# BloodCell

**See everything. Touch nothing.**

[English](README.md) · [Русский](README.ru.md) · Français

Version 0.1.0 | MIT | Blood 0.0.26 | En développement

BloodCell est un visualiseur natif de l’espace disque, écrit en [Blood](https://github.com/anomalyco/blood). Il analyse les métadonnées des fichiers et dossiers sans lire le contenu des fichiers ni proposer d’opérations qui modifient les données analysées.

## Captures d’écran

BloodCell 0.1.0 sous Linux après une analyse réelle du système de fichiers racine.

![Linux — diagramme annulaire](docs/screenshots/linux-chart.webp)

![Linux — liste des dossiers](docs/screenshots/linux-list.webp)

## Fonctionnalités

- Diagramme annulaire hiérarchique interactif, liste triée par taille et affichage combiné vertical.
- Sélection des volumes, navigation dans les dossiers et chemin cliquable.
- Analyse à la demande, compteur d’objets, suivi des éléments ignorés et annulation.
- Tailles logique et allouée distinctes ; liens physiques comptés une seule fois.
- Interface en anglais, russe et français, thèmes clair et sombre.
- Profondeur du diagramme réglable avec −/+ ; la molette sur le diagramme ne change pas la profondeur.
- Résultats conservés en mémoire uniquement. Pas de nettoyage, suppression, export, télémétrie, sauvegarde de paramètres ni instantanés.

## Plateformes

| Plateforme | État |
| --- | --- |
| Windows x64 | L’utilisateur a confirmé le lancement et l’analyse de volumes NTFS avec la version 0.1.0 précédente ; les dernières modifications restent à retester. |
| Linux x64 | Compilation native, fenêtre graphique et analyse réelle du système de fichiers racine confirmées par l’utilisateur (580 417 objets). |
| macOS | Non vérifié. |

Sous Windows, seuls les volumes locaux NTFS sont analysés. Sous Linux, l’analyse se limite au point de montage racine. Les résultats ne constituent pas un instantané atomique et peuvent différer de l’espace occupé indiqué par le système.

## Compilation

Le dépôt contient les sources. Installez [Blood v0.0.26](https://github.com/anomalyco/blood/releases/tag/v0.0.26) et ajoutez-le au PATH. Sous Windows, les outils C++ de Visual Studio et un SDK Windows sont nécessaires.

Dans PowerShell, depuis le dossier du projet :

```powershell
.\build-and-run.cmd
```

Le script initialise MSVC x64, résout les dépendances et ne lance l’application que si la compilation réussit. Il ne modifie pas la stratégie d’exécution de PowerShell ni les restrictions du compilateur.

Sous Linux, après installation de Blood et des dépendances graphiques système :

```bash
mkdir -p "$HOME/.local/bin"
blood pkg lock &&
blood build bloodcell.main -o "$HOME/.local/bin/BloodCell" &&
"$HOME/.local/bin/BloodCell"
```

La compilation et le lancement de BloodCell ne nécessitent pas sudo. Le binaire est placé sur le disque système de l’utilisateur, ce qui évite les restrictions d’exécution sur une clé FAT32 montée avec `showexec`. Voir [BUILD.md](BUILD.md) pour les dépendances et les erreurs connues.

## Sécurité et limites

Le scanner est limité à l’énumération des métadonnées. Il ne dispose pas d’une capacité générale d’écriture, de réseau ou de lancement de processus. Les bibliothèques natives s’exécutent cependant avec les privilèges du processus : l’isolation complète au niveau du système n’est pas démontrée. BloodCell n’est pas un dispositif de blocage d’écriture à usage forensique. La sauvegarde d’instantanés n’est pas implémentée.

L’analyse utilise encore la boucle d’interface. Le lissage, les séparateurs adaptatifs, le regroupement des petits secteurs et le traitement en arrière-plan sont prévus pour la version 0.2.0.

Voir [SECURITY.md](SECURITY.md), [TESTING.md](TESTING.md), [ROADMAP.md](ROADMAP.md) et [CONTRIBUTING.md](CONTRIBUTING.md).

## Licence

[MIT](LICENSE). Licences des dépendances : [Blood](LICENSE-Blood) et [mentions de tiers](THIRD-PARTY-NOTICES.md).
