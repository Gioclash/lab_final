# TP4 — Patrouille Impériale

Le projet représente une patrouille de trois chasseurs TIE/in volant en formation devant l’Étoile de la Mort dans l’espace. 
L’idée était de mettre en valeur des matériaux métalliques, des panneaux solaires sombres et des accents lumineux sobres (réacteurs rouges, fenêtres de la l'Étoile et tirs laser verts) 
avec une ambiance spatiale comme dans la saga avec l'ajout d'un soleil.

Le modèle 3D et les textures du chasseur ainsi que ceux de l'Étoile noire proviennent de Sketchfab. 
Leur source et crédit associé se trouve à la fin  du document.
La mise en scène, les tirs laser, le fond étoilé et les effets ont été réalisés pour ce travail. 
Aucun modèle ni aucune scène des anciens TPs n’a été repris.

## Compilation et lancement

Il faut CMake, un compilateur C++20, OpenGL 3.3, SFML 3, GLM et glbinding.
ImGui et cgltf sont déjà inclus dans le dépôt. Depuis la racine du projet, sur la machine du labo :

```bash
cmake -S src -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --parallel
./build/TP
```

Sur une autre machine, remplacer `/opt/vcpkg` par le chemin de son installation.
CMake copie les shaders, les modèles et les textures à côté de l’exécutable.
Une session graphique est nécessaire pour ouvrir la fenêtre.

## Contrôles

| Touche ou action | Effet |
| --- | --- |
| Glisser avec le bouton gauche | Tourner autour de la scène |
| Flèches gauche/droite ou A/D | Tourner la caméra |
| Flèches haut/bas | Changer la hauteur de vue |
| Molette ou W/S | Zoomer et dézoomer |
| H | Afficher ou cacher le panneau |
| P | Mettre les animations en pause |
| R | Revenir à la vue de départ |
| F12 | Enregistrer une image dans `screenshots/` |
| Échap | Quitter |

Le panneau ImGui permet de choisir entre trois ambiances et de régler l’émission, l’exposition, le bloom, la densité de poussière et la vitesse de vol.
Les cases permettent de comparer le rendu avec et sans rayons volumétriques, diffusion spatiale, ombres, particules ou tirs laser. 
Le curseur de normal mapping à zéro permet de voir ce qu’apporte la carte de normales sur l’Étoile de la Mort, 
et mettre le bloom à zéro retire le halo autour des moteurs et des lasers. 
Une orbite automatique est aussi disponible.

## Techniques utilisées

### Modèles, transformations et textures — E1 à E5

Les deux scènes (l’Étoile de la Mort et le chasseur) sont chargées avec leurs positions, normales, coordonnées UV, hiérarchies de nœuds et matériaux PBR à l’aide de `cgltf`.
Puis elles sont dessinées via des VAO et buffers d’indices et de sommets. Une capsule procédurale génère également la géométrie des tirs laser. 
L’escadrille compte trois chasseurs positionnés en formation avec leur translation, inclinaison, roulis et mise à l’échelle propres, devant l'Étoile de la mort en arrière-plan.

Les shaders GLSL calculent l’éclairage PBR, les ombres, les particules, le ciel étoilé et le post-traitement. Les textures des deux modèles fournissent la couleur de base, la rugosité/métallicité, les normales et l’émission. ImGui sert à ajuster les paramètres pendant que la scène tourne.

### Animations — E6

Les trois chasseurs suivent une légère oscillation avec un roulis continu qui dépendent de la vitesse de vol. L’Étoile de la Mort tourne lentement en arrière-plan. 
Des particules rouges s’échappent des réacteurs des chasseurs, ainsi que de la poussière cosmique défile pour donner la sensation de vitesse. 
Des tirs de lasers verts partent périodiquement des canons.

### Éclairage et normal mapping — E7

L’éclairage est calculé par fragment à partir de la normale, de la direction de vue, d’une source solaire directionnelle et des lumières locales rouges émises par les réacteurs sur l’intérieur des ailes. 
Le ciel et l'Étoile Noire servent également de réflexion analytique sur la vitre du cockpit et les surfaces métalliques.

Le normal mapping ajoute du relief aux plaques et aux tranchées de l’Étoile de la Mort sans ajouter de triangles. Le repère tangent est reconstruit à partir des dérivées écran de la position et des UV, 
puis la carte de normales perturbe la normale utilisée dans l’éclairage.

### Rendu en texture et bloom — E8

La scène est d’abord rendue dans un framebuffer avec une texture couleur HDR RGBA16F et une texture de profondeur. Les couleurs lumineuses dépassent 1 afin de conserver l’intensité des réacteurs, des fenêtres et des lasers.

Les zones les plus brillantes sont extraites puis floutées à demi-résolution avec dix passes gaussiennes alternant les directions horizontale et verticale sur deux framebuffers en ping-pong. 
Le résultat est ensuite additionné à l’image finale pour créer le halo lumineux.

### Diffusion spatiale et matériau PBR — E8 et technique avancée proposée pour E12

Une légère diffusion atmosphérique est calculée par ray marching. Pour chaque pixel, un rayon est reconstruit à l’aide de l’inverse de la matrice vue-projection jusqu’à la profondeur de la scène. Le shader intègre la transmission de Beer–Lambert sur 28 pas avec du bruit 3D animé, une fonction de phase de Henyey–Greenstein, du tramage par *Interleaved Gradient Noise* (IGN) et la carte d’ombres pour projeter des rayons discrets dans la poussière spatiale.

Le matériau suit un modèle PBR Cook–Torrance (distribution GGX, masquage Smith et Fresnel Schlick) en flux métallique/rugosité glTF, complété par une réflexion environnementale analytique adaptée au verre du cockpit et à l’acier brossé.

### Ombres et finition du rendu

Une carte de profondeur de 2048 × 2048 est rendue depuis la lumière solaire autour de l’escadrille. Les chasseurs utilisent un filtre PCF 3 × 3 avec biais adaptatif pour adoucir leurs ombres portées sur les ailes et le fuselage. En fin de pipeline, une courbe de tone mapping ACES, une légère vignette, la correction gamma et un léger dithering ramènent l’image HDR vers l’affichage.

## Choix visuels — E10 à E14

La palette repose sur le contraste sobre entre le noir profond de l’espace, le gris métallique des coques et les petites touches lumineuses rouges et vertes. Garder une brume très légère évite d’aplatir l’Étoile de la Mort à l’arrière-plan tout en laissant apparaître des rayons discrets près des vaisseaux.

## Limites et vérifications

La réflexion environnementale est analytique et ne repose pas sur une cubemap dynamique, et la carte d’ombres ne couvre que la zone des chasseurs en avant-plan. Les tirs laser ne gèrent pas de collisions et l’intégration volumétrique reste limitée à une diffusion simple.

La compilation Release et Debug ainsi que l’exécution ont été vérifiées sous Windows avec OpenGL 3.3, incluant 90 trames d’auto-test sans erreur OpenGL détectée. Le test change les ambiances, redimensionne la fenêtre et bascule les différents effets. Pour le relancer :

```bash
./build/TP --self-test
```

Pour enregistrer une image à un temps fixe :

```bash
./build/TP --frames 3 --time 0.4 --no-ui --validate --capture screenshots/rendu.png
```

## Sources et crédits

- **Death Star - Star Wars** de SebastianSosnowski (https://sketchfab.com/3d-models/death-star-star-wars-3d5f01485e9e4e8b9d995d7764341afe), licence **CC-BY-NC-ND-4.0** (http://creativecommons.org/licenses/by-nc-nd/4.0/). Modèle utilisé tel quel sans modification.
- **Star Wars: TIE/in Interceptor** de Daniel (https://sketchfab.com/3d-models/star-wars-tiein-interceptor-80171ec2930b4949836bcf24d9694c41), licence **CC-BY-4.0** (http://creativecommons.org/licenses/by/4.0/).
- **cgltf** (https://github.com/jkuhlmann/cgltf), licence MIT : chargement léger des fichiers glTF 2.0 et binaires sans dépendance externe. La notice est dans `cgltf/LICENSE`.
- Squelette et intégration ImGui fournis pour INF2705.
- **Dear ImGui**, Omar Cornut et contributeurs, licence MIT (`imgui/LICENSE.txt`).
- **SFML 3**, licence zlib/png : fenêtre, événements et chargement des images.
- **GLM**, licences MIT/Happy Bunny : calculs vectoriels et matrices.
- **glbinding**, licence MIT : accès aux fonctions OpenGL.

## Archive de remise

```bash
python3 tools/package.py
```

Cette commande crée `INF2705_remise_TP4.zip` avec les sources, les shaders, `cgltf`, les modèles, les textures et le README. Les fichiers de compilation et les caches de l’éditeur sont exclus.
