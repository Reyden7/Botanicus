---
name: ue-optimization
description: "Diagnostiquer et optimiser FPS, CPU, GPU, mémoire, Tick, allocations ou trafic réseau du jeu Unreal. Pas pour les crédits Codex."
---

# Performances du jeu
1. Définir le symptôme, la scène et la métrique visée (temps de frame, appels Tick, allocations, fréquence de RPC, etc.). Rechercher les mesures déjà disponibles avant de profiler.
2. Identifier le chemin chaud réel. Distinguer coût CPU/game thread, render thread, GPU et réseau ; ne pas supposer qu'une baisse de FPS vient du C++.
3. Examiner uniquement les acteurs/composants concernés : fréquence de Tick, créations répétées d'objets, requêtes spatiales, effets, temporisations, réplication. Préférer événements, timers, réutilisation et caches avec invalidation explicite.
4. Préserver la qualité visuelle, le comportement et la cohérence réseau. Ne modifier ni scalability globale ni fréquence de simulation sans justification.
5. Comparer avant/après dans des conditions équivalentes (si mesure possible). Distinguer gain mesuré et hypothèse ; éviter tout chiffre inventé. Pas de benchmark global automatique.
