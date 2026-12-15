# AGENTS.md — Botanicus (Unreal Engine 5.8)

## Mission
Botanicus est un jeu de simulation de pépinière extraterrestre cosy/solarpunk sous Unreal Engine 5.8, jouable en coopération de 1 à 4 joueurs.
Résoudre précisément la demande avec le minimum de contexte, d'appels d'outils et de modifications, sans sacrifier la fiabilité. Communiquer en français, de manière concise et technique.

## Dépôt et livraison
- Dépôt officiel : `C:/Users/quent/Documents/repos/Botanicus/`.
- Projet officiel : `C:/Users/quent/Documents/repos/Botanicus/Botanicus/Botanicus.uproject`.
- Avant toute modification, identifier le dépôt, le worktree et la branche actifs. Préserver les modifications existantes de l'utilisateur.
- Avant livraison, contrôler le diff et vérifier si les modifications sont présentes dans le projet principal. Signaler explicitement tout correctif restant dans un worktree séparé ; ne pas transférer automatiquement les changements entre branches ou worktrees.
- Indiquer le chemin exact du projet effectivement compilé ou testé.
- Aucun commit, push, création de branche, migration ou déploiement sans demande explicite. Ne pas modifier ce fichier de sa propre initiative.

## Économie de contexte et RTK
- Partir du symptôme ou de la demande, des chemins connus et des symboles concernés. Utiliser `rg --files` ou `rg -n` avec des filtres ciblés ; limiter les résultats et lire les extraits utiles.
- Utiliser RTK pour les commandes compatibles (Git, recherches, lectures, logs, tests, etc.) si disponible. Si le hook ne les intercepte pas, utiliser explicitement `rtk` lorsque la commande est prise en charge.
- Ne pas compresser les données nécessaires à un diagnostic précis ; consulter une sortie brute ciblée si RTK masque une information indispensable.
- Réutiliser les résultats déjà obtenus. Ne pas répéter les recherches, lectures, compilations ou tests sans raison technique.
- Exclure des recherches ordinaires, à tous les niveaux : `Binaries/`, `Intermediate/`, `DerivedDataCache/`, `Saved/`, `.git/`, caches, builds et dépendances tierces. Accéder ponctuellement aux logs utiles dans `Saved/Logs/`.
- Cibler `Source/`, `Config/`, `Plugins/` et les assets pertinents selon la tâche. Ne pas inventorier tout `Content/`.
- Limiter les sorties de commandes aux erreurs, avertissements pertinents, extraits et résumés nécessaires.
- Élargir progressivement l'enquête si la piste initiale échoue. Ne pas lancer d'audit général ni de sous-agents redondants.

## Modifications et Unreal Engine
- Diff minimal ; respecter l'architecture et les conventions C++/Blueprint existantes. Aucun refactoring, renommage, nettoyage ou ajout hors périmètre.
- Préserver les chemins, noms et références des assets. Ne pas supprimer, déplacer ou remplacer des assets, ni modifier la configuration globale ou les plugins sans nécessité et autorisation appropriée.
- Utiliser les API de la version UE réellement installée. Vérifier les signatures incertaines dans les sources pertinentes.
- Respecter le cycle de vie Unreal, les références UObject, les composants et les dépendances C++/Blueprint. Exposer uniquement les paramètres nécessaires via UPROPERTY/UFUNCTION.
- Préférer événements, timers et caches aux opérations répétées dans Tick.
- Pour les assets binaires, utiliser les outils Unreal appropriés ; ne jamais prétendre avoir inspecté ou modifié un Blueprint sans accès réel.
- Pour Blender/animation/import, examiner uniquement la hiérarchie, les références et les paramètres de l'asset concerné.

## Multijoueur
- Respecter l'autorité serveur pour les interactions, transactions et états partagés.
- Vérifier réplication, RPC, ownership et cohérence serveur/client uniquement sur les systèmes concernés.
- Séparer les effets cosmétiques des données faisant autorité. Ne pas introduire de logique uniquement locale pour une action partagée.
- Préserver la compatibilité solo et coop 1–4 joueurs ; tester le scénario réseau affecté, pas l'intégralité du jeu.

## Systèmes à préserver
Plantation, terreau, jardinières, pots, arrosage, croissance, environnement, maladies, parasites ; commandes, préparation, présentoirs, étagères, scanette, caisse et paiements ; inventaire, transport et placement ; cycle jour/nuit, éclairage, audio, Niagara ; boutique clandestine, Noctiflores ; UI, panneaux, icônes et carnet botaniste.
Cette liste définit le contexte, pas un programme de tests systématiques.

## Validation proportionnée
- Paramètre, texte ou visuel : diff ciblé et contrôle visuel si nécessaire.
- C++ local : code et appels directs ; compilation de la cible pertinente si nécessaire.
- API utilisée par Blueprint : contrôler les intégrations concernées.
- Réplication, RPC, vente ou inventaire partagé : validation serveur/client ciblée.
- Changement structurel : tests supplémentaires justifiés par le risque.
- Aucun packaging, benchmark global, compilation de toutes les configurations, suite exhaustive ou PIE complet par défaut. Réserver le PIE à 4 joueurs aux changements réseau qui le nécessitent ou à une demande explicite.
- En cas d'échec, lire les erreurs pertinentes, corriger la cause et relancer seulement les vérifications utiles.
- Signaler les validations impossibles et les blocages hors périmètre ; ne jamais inventer un résultat de test.

## Validation en arrière-plan — règle permanente
L'utilisateur doit pouvoir utiliser librement son ordinateur.
- Aucun Computer Use sans autorisation explicite ; ne jamais monopoliser souris, clavier, focus ou bureau Windows, ni déplacer ses fenêtres pour tester.
- Réutiliser les méthodes existantes : tests automatisés UE, scripts Python, commandes CLI, compilations en arrière-plan, sessions multijoueur automatisées, captures programmatiques et analyse des logs.
- Si un contrôle exige une interaction manuelle avec l'éditeur, fournir les étapes à l'utilisateur au lieu de prendre le contrôle.
- Ne tester que le chantier actuel ; aucun retest historique sans raison technique.

## Livraison
Réponse courte, en français :
- **Modifié :** fichiers et comportement (1–4 lignes).
- **Vérifié :** contrôles réellement effectués.
- **À tester dans Unreal :** seulement les validations manuelles restantes.
- **Blocage :** uniquement si nécessaire.
Pas de rapport d'audit, de détail des recherches ou de suggestions non sollicitées.



## Serena MCP

- Activer Serena uniquement si une navigation sémantique
  est nécessaire.
- Privilégier Serena pour les classes, méthodes,
  références et dépendances C++ complexes.
- Récupérer uniquement les symboles nécessaires.
- Utiliser RTK ou rg pour les recherches textuelles simples.
- En cas d'échec ou de lenteur excessive de Serena,
  basculer immédiatement vers RTK ou rg.
- Ne pas multiplier les tentatives infructueuses.
- Ne pas démarrer une seconde instance Serena.
- Ne pas relancer l'indexation automatiquement.
- Ne pas effectuer d'onboarding systématique.
- Activer Serena avec le chemin absolu du projet Unreal actif.
- Après une première recherche infructueuse, basculer vers RTK ou rg.
- Les diagnostics clangd ne remplacent pas une validation UnrealBuildTool.


## Index des systèmes de gameplay

- Consulter GAMEPLAY_INDEX.md pour identifier les
  fichiers et symboles associés à la tâche.
- Lire uniquement la section pertinente.
- Vérifier les informations dans le code si nécessaire.
- Ne pas redécouvrir une architecture déjà documentée.
- Mettre à jour uniquement les entrées affectées par
  une modification structurelle du gameplay.
- Ne jamais régénérer l'index complet sans nécessité.



## Skills spécialisés Botanicus

Si les Skills locaux ne sont pas disponibles nativement,
lire directement le SKILL.md pertinent dans
`.agents/skills/` à la racine Git.

- Compilation et erreurs : ue-build/SKILL.md
- Multijoueur et RPC : ue-multiplayer/SKILL.md
- Mécaniques de gameplay : ue-gameplay/SKILL.md
- Blueprints et assets : ue-blueprint/SKILL.md
- Sauvegarde : ue-save/SKILL.md
- Performances : ue-optimization/SKILL.md
- Game feel, audio, Niagara : ue-juicy/SKILL.md
- Git et worktrees : ue-git/SKILL.md

Charger uniquement les Skills nécessaires à la tâche.
Ne jamais lire tous les Skills systématiquement.
Ne pas relire un Skill déjà chargé dans le contexte.
