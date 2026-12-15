---
name: ue-multiplayer
description: "Modifier ou corriger les RPC, la réplication, l’ownership et les divergences serveur/client de Botanicus. Pas pour un effet strictement local."
---

# Réplication et coopération
1. Lire les sections pertinentes de `GAMEPLAY_INDEX.md`, puis retrouver l'acteur, le composant ou le contrôleur réellement responsable de l'action.
2. Identifier l'initiateur, l'owner réseau, le rôle serveur/client, l'état faisant autorité et les RPC déjà utilisés. Préserver les règles de validation serveur (distance, cible, inventaire, coûts selon le cas).
3. Vérifier les propriétés répliquées, `GetLifetimeReplicatedProps`, conditions de réplication et `OnRep` concernés. Éviter les RPC à chaque Tick, multicasts d'état persistant et effets joués deux fois sur le listen server.
4. Vérifier le client tardif si le changement touche un état durable ; distinguer la présentation locale de l'état partagé. Consulter `ue-save` seulement si la persistance change.
5. Valider le scénario affecté avec serveur et client si possible sans monopoliser le bureau ; ajouter d'autres clients uniquement si le risque le justifie. Signaler les scénarios non testés.
