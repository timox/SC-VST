# Timox SC Probe

Insérez Probe sur une piste stéréo. Cliquez sur **Charger** puis sur un effet VST3 installé et de confiance. Son code sera exécuté dans le processus qui héberge Probe. Le bouton **Interface** ouvre sa fenêtre. Les flèches parcourent les paramètres publics, les barres permettent de régler les paramètres modifiables. Les commandes apparaissent en orange et les retours du processeur en vert. Certains effets ne renvoient aucune mesure.

**Sortie** fait entendre le traitement. **Entrée alignée** retarde le signal original de la latence déclarée par l’effet. **Différence** soustrait cette entrée à la sortie, sans normalisation. Baissez le volume avant de l’activer. Un écart de niveau ou de phase suffit à faire entendre un résidu. Une latence non déclarée ne peut pas être compensée automatiquement.

Le graphique compare la répartition de l’énergie avant et après l’effet dans douze bandes. Choisissez un bus A à H libre puis la même lettre dans Modulation de Direct ou TimoxVasio SC FX. La mesure envoyée reste celle du traitement, quelle que soit l’écoute. La sensibilité amplifie la modulation. Le mode Bypass coupe la transmission et fait entendre l’entrée alignée.

Probe accepte la première classe d’effet d’un module avec une entrée et une sortie stéréo en virgule flottante 32 bits. Il ne gère pas le MIDI, les entrées auxiliaires ni les instruments. La compensation accepte jusqu’à 262144 échantillons. Gardez la fenêtre Probe ouverte lors d’un changement de latence. Pour un module en dehors des dossiers standard, définissez SC_PROBE_PATH avec le chemin absolu du bundle .vst3 avant de démarrer votre hôte.

L’état du processeur invité est conservé si celui-ci le fournit. À la réouverture d’un projet, choisissez à nouveau le même module dans **Charger** pour rappeler les réglages. Le projet ne peut pas charger directement un chemin arbitraire. Tant qu’aucun module n’est chargé, le son passe sans traitement.
