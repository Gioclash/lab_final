# TP4 — Mycelium

Le projet représente une clairière de champignons bioluminescents. Le champignon
central éclaire la scène en turquoise, avec quelques petits champignons roses,
bleus et jaunes autour. Des spores montent dans l’air et des filaments lumineux
parcourent le sol. L’idée était de donner l’impression que la forêt est vivante,
surtout avec les variations de lumière et les animations lentes.

Le modèle et les textures viennent du matériel fourni pour le TP4. La disposition
de la scène, le terrain et les effets ont été faits pour ce travail. Aucun modèle
ni aucune scène des anciens TPs n’a été repris.

## Compilation et lancement

Il faut CMake, un compilateur C++20, OpenGL 3.3, SFML 3, GLM et glbinding.
ImGui est déjà inclus. Depuis la racine du projet, sur la machine du labo :

```bash
cmake -S src -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --parallel
./build/TP
```

Sur une autre machine, remplacer `/opt/vcpkg` par le chemin de son installation.
CMake copie les shaders, le modèle et les textures à côté de l’exécutable.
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

Le panneau ImGui permet de choisir entre trois ambiances et de régler l’émission,
l’exposition, le bloom et la densité de brume. Les cases permettent de comparer
le rendu avec et sans ombres, brume ou spores. Le curseur de normal mapping à zéro
permet de voir ce qu’apporte la carte de normales. Pour enlever le halo, mettre
le bloom à zéro. Une orbite automatique est aussi disponible.

## Techniques utilisées

### Modèles, transformations et textures — E1 à E5

Le modèle PLY est chargé avec ses positions, normales et coordonnées de texture,
puis dessiné avec un VAO et des buffers de sommets et d’indices. La scène contient
24 arbres-champignons. Chacun a une position, une rotation et une échelle propres.
Le sol est un maillage généré dans le programme.

Les shaders GLSL calculent l’éclairage, les ombres, les particules et les effets
sur l’image finale. Les cinq textures fournies servent à la couleur, aux normales,
à l’émission, à la rugosité et à l’occlusion ambiante. ImGui sert à modifier les
paramètres pendant que la scène tourne.

### Animations — E6

Les spores suivent des trajectoires ascendantes avec une petite oscillation.
Elles apparaissent et disparaissent progressivement pour éviter les coupures.
L’émission des champignons pulse avec un décalage selon la position. Une onde
lumineuse parcourt aussi les filaments du sol et le bruit de la brume se déplace.
Ces animations utilisent le temps écoulé plutôt que le nombre de trames.

### Éclairage et normal mapping — E7

L’éclairage est calculé par fragment à partir de la normale, de la direction de
vue et des lumières. Une lumière directionnelle bleue représente la lune. Deux
lumières ponctuelles donnent une teinte locale autour de la colonie. Cela aide
à distinguer les volumes et à ancrer les pieds des champignons au sol.

Le normal mapping ajoute du relief aux surfaces sans ajouter de triangles.
Le repère tangent est reconstruit à partir des dérivées de la position et des UV.
La carte de normales modifie ensuite la normale utilisée pour l’éclairage.
Les détails de l’écorce et des lamelles réagissent ainsi à la lumière.

### Rendu en texture et bloom — E8

La scène est d’abord rendue dans un framebuffer avec une texture couleur HDR
RGBA16F et une texture de profondeur. Les couleurs peuvent dépasser 1, ce qui
permet de conserver l’intensité des parties émissives.

Les zones lumineuses sont extraites, puis floutées à demi-résolution avec dix
passes gaussiennes alternant les directions horizontale et verticale. Deux
framebuffers sont utilisés pour éviter de lire et d’écrire dans la même texture.
Le résultat est ajouté à l’image pour former le halo autour des champignons.

### Brume volumétrique — E8 et technique avancée proposée pour E12

La brume est calculée par ray marching. Pour chaque pixel, un rayon est reconstruit
avec l’inverse de la matrice vue-projection. La profondeur de la scène arrête
l’intégration à la première surface opaque. Le shader prend 40 échantillons
sur le rayon et accumule la lumière diffusée.

La transmission suit la loi de Beer–Lambert. La densité diminue avec la hauteur
et varie avec un bruit 3D animé. La fonction de phase de Henyey–Greenstein contrôle
la diffusion selon la direction de la lumière. La carte d’ombres est également
consultée dans le volume : la brume reçoit moins de lumière derrière les objets.
Cet effet donne de la profondeur entre les champignons proches et ceux du fond.

L’éclairage par fragment et le normal mapping sont les deux concepts proposés
pour E7; le rendu en texture avec bloom et l’intégration volumétrique sont ceux
proposés pour E8. Leur classement exact dans les cours reste à confirmer avec
le chargé, puisque les diapositives ne sont pas dans le dépôt.

### Ombres et finition du rendu

Une carte de profondeur de 2048 × 2048 est rendue depuis la lumière directionnelle.
Les surfaces utilisent neuf comparaisons de profondeur, soit un filtre PCF 3 × 3,
pour adoucir les ombres. Un biais limite les défauts sur les surfaces éclairées.

Le matériau utilise un éclairage Cook–Torrance avec une distribution GGX,
un masquage Smith et un Fresnel Schlick. La texture de rugosité règle la forme
des reflets. À la fin, une courbe de tone mapping de type ACES et une correction
gamma ramènent les couleurs HDR vers l’affichage. Une légère vignette et du
bruit de dithering complètent l’image.

## Choix visuels — E10 à E14

Le turquoise relie les champignons, les spores et les filaments. Les petites
touches roses et jaunes évitent que toute la scène ait la même couleur.
Les arbres éloignés et la brume créent plusieurs plans autour du sujet central.

Les motifs lumineux des chapeaux et du sol sont procéduraux. Leur animation,
combinée aux spores, sert l’idée d’un réseau vivant. Le bloom rend l’émission
visible au-delà des contours, tandis que les ombres gardent les objets lisibles.
La diffusion volumétrique et le matériau GGX sont les techniques avancées
proposées. Le README documente les concepts pour E9; les critères artistiques
et l’originalité restent à l’appréciation du jury.

## Limites et vérifications

La brume utilise une diffusion simple, sans diffusion multiple. Les lumières
locales sont placées à la main : chaque lamelle émissive n’est pas une vraie
source lumineuse. La carte d’ombres couvre une zone limitée et les spores
n’ont pas de collisions. Le ray marching coûte davantage à haute résolution.

La compilation Release et l’exécution ont été vérifiées sous Linux. Une version
extraite de l’archive a aussi été compilée et exécutée sous OpenGL 3.3, avec
90 trames de validation sans erreur OpenGL détectée. Le test change les ambiances,
redimensionne la fenêtre et désactive puis réactive les effets. Pour le relancer :

```bash
./build/TP --self-test
```

Pour enregistrer une image à un temps fixe :

```bash
./build/TP --frames 3 --time 8 --no-ui --validate --capture screenshots/rendu.png
```

Les vérifications OpenGL par trame sont réservées au mode de validation.
Le projet Visual Studio n’a pas été testé sous Windows.

## Sources et crédits

- Modèle et textures du TP4 : **« Mushroom Tree » de Mahdi**, disponible sur
  https://skfb.ly/pq8KA, sous licence **CC BY 4.0** :
  https://creativecommons.org/licenses/by/4.0/.
  Le modèle est recentré et redimensionné au chargement. Les teintes et les motifs
  émissifs sont modifiés dans les shaders; les images fournies sont conservées.
- Squelette et intégration ImGui fournis pour INF2705. La boucle de fermeture
  a été adaptée pour libérer les ressources avant de détruire le contexte OpenGL.
- **Dear ImGui**, Omar Cornut et contributeurs, licence MIT : panneau de contrôle.
  La notice est dans `imgui/LICENSE.txt`.
- **SFML 3**, licence zlib/png : fenêtre, événements et chargement des images.
- **GLM**, licences MIT/Happy Bunny : calculs vectoriels et matrices.
- **glbinding**, licence MIT : accès aux fonctions OpenGL.

Aucune bibliothèque ni aucun asset supplémentaire n’a été ajouté pour le rendu.
Le développement a été réalisé avec l’aide de Codex.

## Archive de remise

```bash
python3 tools/package.py
```

Cette commande crée `INF2705_remise_TP4.zip` avec les sources, les shaders,
le modèle, les textures et le README. Les fichiers de compilation et les caches
de l’éditeur sont exclus.
