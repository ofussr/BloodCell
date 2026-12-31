<img src="assets/BloodCell.svg" width="96" height="96" alt="">

# BloodCell

**See everything. Touch nothing.**

[English](README.md) · [Русский](README.ru.md) · Français

Version 0.2.0 | MIT | Blood 0.0.26 | En développement

BloodCell est un visualiseur natif de l’espace disque, écrit en [Blood](https://github.com/anomalyco/blood). Il analyse les métadonnées des fichiers et dossiers sans lire le contenu des fichiers ni proposer d’opérations qui modifient les données analysées.

## Captures d’écran

BloodCell 0.1.0 sous Linux après une analyse réelle du système de fichiers racine.

![Linux — diagramme annulaire](docs/screenshots/linux-chart.webp)

![Linux — liste des dossiers](docs/screenshots/linux-list.webp)

## Fonctionnalités

- Diagramme annulaire hiérarchique interactif, liste triée par taille allouée et affichage combiné vertical.
- Sélection des volumes locaux (sous Linux, y compris un `/home` séparé), navigation dans les dossiers et chemin cliquable. Le bouton « Actualiser » trouve les disques branchés plus tard ; un disque qui ne répond pas ne retarde ni la fenêtre ni les autres.
- Liste continue à défilement, quel que soit le nombre d’éléments du dossier.
- Analyse à la demande dans un fil d’exécution séparé (un disque lent ne fige pas la fenêtre), compteur d’objets, suivi des éléments ignorés et annulation.
- Diagramme, tri et pourcentages fondés sur la taille allouée ; la taille logique est affichée à côté. Liens physiques comptés une seule fois.
- Interface en anglais, russe et français, thèmes clair et sombre.
- Les éléments trop petits sont regroupés dans un secteur gris « Autres » ; le survol indique leur nombre et leur taille.
- Les détails de l’analyse sont repliés sous ▼ : éléments ignorés par motif et espace invisible pour le programme. Un résultat partiel reste visible.
- Profondeur du diagramme réglable avec −/+ ; la molette sur le diagramme ne change pas la profondeur.
- Résultats conservés en mémoire uniquement. Pas de nettoyage, suppression, export, télémétrie, sauvegarde de paramètres ni instantanés.

## Plateformes

| Plateforme | État |
| --- | --- |
| Windows x64 | Version 0.2.0a5 compilée et testée par l’utilisateur sur de vrais disques NTFS, dont un contenant 391,6 Go ; 508 570 objets en 20 secondes environ. La 0.2.0 est le même programme avec son icône, qui n’a pas encore été vue sous Windows. Mise à l’échelle de 175 % et 200 % testée avec la 0.2.0a1. |
| Linux x64 | Compilation native, fenêtre graphique et analyse réelle du système de fichiers racine confirmées par l’utilisateur avec la version 0.1.0 (580 417 objets). Version 0.2.0 compilée et essayée uniquement sur un écran virtuel. |
| macOS | Non vérifié. |

Sous Windows, seuls les volumes locaux NTFS sont analysés. Sous Linux, chaque volume local est analysé séparément, sans passer aux autres points de montage. Les fichiers OneDrive sont comptés selon l’espace occupé sur le disque et ne sont pas téléchargés ; cela a été confirmé sous Windows avec une imitation de client cloud (`tests\fake-cloud.cmd`), pas avec un dossier OneDrive réel. Les résultats ne constituent pas un instantané atomique et peuvent différer de l’espace occupé indiqué par le système.

## Paquets GitHub Actions

Ouvrez **Actions → Build desktop packages → Run workflow**. Laissez `source_ref` vide pour compiler la branche sélectionnée, ou indiquez un tag ou le SHA d’un commit. Cinq cibles indépendantes : Windows x86_64 et x86_64-v3, Linux x86_64, x86_64-v3 et aarch64. Les archives sont disponibles dans les résultats du workflow ; aucune release n’est publiée automatiquement. Le résumé de chaque tâche indique le SHA-256 de l’archive et le commit source.

Le CI utilise Blood 0.0.28 ; les instructions manuelles ci-dessous conservent la version 0.0.26 précédemment testée. Les paquets Linux ciblent Ubuntu 24.04 et incluent wgpu-native ; les bibliothèques et pilotes graphiques du système restent nécessaires. La première exécution du CI reste à valider.

## Compilation

Le dépôt contient les sources. Installez [Blood v0.0.26](https://github.com/anomalyco/blood/releases/tag/v0.0.26) et ajoutez-le au PATH. Sous Windows, les outils C++ de Visual Studio et un SDK Windows sont nécessaires.

Dans PowerShell, depuis le dossier du projet :

```powershell
.\build-and-run.cmd
```

Le script initialise MSVC x64, résout les dépendances et ne lance l’application que si la compilation réussit. Il ne modifie pas la stratégie d’exécution de PowerShell ni les restrictions du compilateur. Compilez depuis un disque NTFS : Blood 0.0.26 ne peut pas effectuer l’édition de liens sur FAT32 ou exFAT, formats courants des clés USB.

Sous Linux, après installation de Blood et des dépendances graphiques système :

```bash
sh build-and-run.sh
```

Le script place le programme dans `~/.local/bin/BloodCell` et ne le lance pas si la compilation échoue. Pour ajouter BloodCell et son icône au menu des applications, exécutez `sh add-to-menu.sh` ; `sh add-to-menu.sh --remove` les retire.

La compilation et le lancement de BloodCell ne nécessitent pas sudo. Le binaire est placé sur le disque système de l’utilisateur, ce qui évite les restrictions d’exécution sur une clé FAT32 montée avec `showexec`. Voir [BUILD.md](BUILD.md) pour les dépendances et les erreurs connues.

## Sécurité et limites

Le scanner est limité à l’énumération des métadonnées. Il ne dispose pas d’une capacité générale d’écriture, de réseau ou de lancement de processus. Les bibliothèques natives s’exécutent cependant avec les privilèges du processus : l’isolation complète au niveau du système n’est pas démontrée. BloodCell n’est pas un dispositif de blocage d’écriture à usage forensique. La sauvegarde d’instantanés n’est pas implémentée.

L’analyse utilise encore la boucle d’interface. Le lissage, les séparateurs adaptatifs, le regroupement des petits secteurs et le traitement en arrière-plan sont prévus pour la version 0.2.0.

Voir [SECURITY.md](SECURITY.md), [TESTING.md](TESTING.md), [ROADMAP.md](ROADMAP.md) et [CONTRIBUTING.md](CONTRIBUTING.md).

## Licence

[MIT](LICENSE). Licences des dépendances : [Blood](LICENSE-Blood) et [mentions de tiers](THIRD-PARTY-NOTICES.md).
