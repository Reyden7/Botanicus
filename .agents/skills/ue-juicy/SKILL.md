---
name: ue-juicy
description: "Ajouter ou ajuster audio, Niagara, animations, emotes, caméra, surbrillance et game feel dans Botanicus. Pas pour une refonte d’une mécanique."
---

# Feedback et présentation
1. Lire la section ciblée de `GAMEPLAY_INDEX.md` (audio/Niagara, animations, caméra ou interaction). Identifier l'événement existant qui doit déclencher le feedback.
2. Réutiliser les catalogues, réglages, relais audio/visuels et systèmes de présentation existants. Vérifier les assets exacts, leurs références et leurs paramètres ; pas de chemin inventé.
3. Définir déclenchement, durée, intensité, arrêt et conditions d'annulation. Pour les animations, préserver l'orientation, les slots/montages et la cohérence de l'objet tenu.
4. Séparer feedback local et partagé ; prévenir les doubles sons/effets sur listen server. Éviter les créations de composants à chaque frame et prévoir leur réutilisation ou nettoyage.
5. Vérifier uniquement les transitions et interactions concernées, notamment début/fin et répétition rapide. Si une validation visuelle nécessite l'éditeur, fournir les étapes manuelles sans prendre le contrôle du bureau.
