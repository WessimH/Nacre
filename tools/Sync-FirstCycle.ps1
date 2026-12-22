# Requires PowerShell 7, gh with repo + project access, and an existing public repository.
[CmdletBinding()]
param([string]$Owner='WessimH',[string]$Repo='Nacre')
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$slug="$Owner/$Repo"
if ((gh api user --jq .login) -ne $Owner) {throw "Compte GitHub inattendu."}
$cycle='Cycle 1 · Parcours Piano Roll'
$board='Nacre · Développement'
$api="repos/$slug"
$milestones=@(gh api --paginate "$api/milestones?state=all" --jq '.[] | @json' | ForEach-Object {ConvertFrom-Json $_})
$milestone=$milestones | Where-Object title -eq $cycle | Select-Object -First 1
if (!$milestone) {
    $milestone=gh api --method POST "$api/milestones" -f "title=$cycle" -f 'due_on=2027-01-04T22:59:59Z' -f 'description=Vérifier dans un projet FL jetable la persistance des notes sur le synthé cible après suppression de Nacre.' | ConvertFrom-Json
}
$tasks=@(
 @('Valider le transfert Mélo dans FL Studio','Générer quatre mesures, transférer vers un autre synthé, supprimer Nacre puis sauvegarder et rouvrir le projet jetable. Joindre version FL, instrument, comparaison des notes et résultat de lecture.',1),
 @('Valider le transfert Drums sur un Sampler FL','Préparer un WAV et transférer une seule piste sur C5. Vérifier la hauteur, le rythme et la lecture après suppression de Nacre et réouverture.',1),
 @('Vérifier le parcours de chargement partiel du kit','Importer quatre pistes dans FL. Vérifier le bilan 4/5, compléter le son manquant puis confirmer les cinq affectations après sauvegarde.',1),
 @('Faire la revue et la rétrospective du cycle 1','Relier les preuves des trois parcours, lister les blocages, choisir une amélioration et proposer le prochain objectif.',1),
 @('Évaluer le phrasé des toplines','Comparer les propositions avec le même son et le même tempo. Joindre deux exemples MIDI et identifier les motifs ou cadences récurrents.',0),
 @('Reproduire le build depuis un clone vierge','Compiler et exécuter les tests Windows depuis un clone vierge. Consigner versions des outils et toute étape manquante.',0)
)
$issues=@((gh issue list --repo $slug --state all --limit 1000 --json title,url | ConvertFrom-Json))
$urls=foreach($task in $tasks){
    $issue=$issues | Where-Object title -eq $task[0] | Select-Object -First 1
    if($issue){$issue.url;continue}
    $opts=@('--repo',$slug,'--title',$task[0],'--body',$task[1])
    if($task[2]){$opts+=@('--milestone',$cycle)}
    gh issue create @opts
}
$projects=(gh project list --owner $Owner --limit 100 --format json | ConvertFrom-Json).projects
$project=$projects | Where-Object title -eq $board | Select-Object -First 1
if(!$project){$project=gh project create --owner $Owner --title $board --format json | ConvertFrom-Json}
gh project link $project.number --owner $Owner --repo $slug
foreach($url in $urls){gh project item-add $project.number --owner $Owner --url $url | Out-Null}
$items=(gh project item-list $project.number --owner $Owner --limit 1000 --format json | ConvertFrom-Json).items
foreach($url in $urls){if($items.content.url -notcontains $url){throw "Tâche absente du tableau : $url"}}
Write-Output $project.url
Write-Output $milestone.html_url
