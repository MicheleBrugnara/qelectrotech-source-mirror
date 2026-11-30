# Moduli di sicurezza Pizzato CS AR: guida rapida

Simboli disponibili: CS AR-01, 02, 04, 05, 06, 07, 08. I nomi dei morsetti
vengono dal catalogo generale Pizzato. Il simbolo non riproduce la posizione
fisica dei morsetti sulla custodia. Prima di cablare controlla sempre le
istruzioni d'uso dell'articolo esatto (tensione, tipo di morsetti).

## Quale modulo

| Modulo   | Contatti di sicurezza | Ausiliario | Pulsante di start | Start monitorato |
|----------|-----------------------|------------|-------------------|------------------|
| CS AR-01 | 2 NA (13-14, 23-24)   | 1 NC (31-32) | S33-S34 | togli il ponte S22-S35 |
| CS AR-02 | 3 NA (13-14, 23-24, 33-34) | nessuno | S33-S34 | togli il ponte S22-S35 |
| CS AR-04 | 3 NA | 1 NC (41-42) | S12-S34 | togli il ponte S22-S35 |
| CS AR-05 | 3 NA | 1 NC (41-42) | S12-S34 | non previsto: usa il CS AR-06 |
| CS AR-06 | 3 NA | 1 NC (41-42) | S12-S34 | sempre monitorato |
| CS AR-07 | 4 NA (13-14 ... 43-44) | 1 NC (51-52) | S33-S34 | togli il ponte S22-S35 |
| CS AR-08 | 2 NA (13-14, 23-24)   | nessuno | S33-S34 | togli il ponte S22-S35 |

Tutti: fino a categoria 4, PL e, SIL CL 3, custodia da 22,5 mm.
CS AR-05, 06 e 08 accettano anche uscite statiche OSSD (barriere
fotoelettriche) sui morsetti S12 e S52.

## Come si collega

1. **Alimentazione:** A1 e A2 (versione ...024 = 24 Vac/dc).
2. **Arresto di emergenza a due canali:** primo contatto NC del fungo tra
   S11 e S12 (canale 1), secondo contatto NC tra S21 e S22 (canale 2).
   Usa due contatti separati dello stesso pulsante, non un ponte.
3. **Start (reset):**
   - manuale: pulsante NA tra i morsetti di start della tabella;
   - automatico: ponte al posto del pulsante (solo se l'analisi dei rischi
     lo permette, per esempio su un riparo e non su un fungo);
   - monitorato: il modulo riparte solo al rilascio del pulsante, quindi un
     pulsante incollato non riavvia la macchina. Si ottiene come indicato
     in tabella.
4. **Retroazione dei contattori (EDM):** metti in serie al pulsante di start
   un contatto NC di ogni contattore comandato dal modulo. Se un contattore
   resta incollato il modulo non riparte.
5. **Uscite:** i contatti NA di sicurezza (13-14, 23-24 ...) tagliano le
   bobine dei contattori di potenza, due contattori in serie per la
   categoria 4. Il contatto NC ausiliario (31-32, 41-42 o 51-52) serve solo
   come segnalazione al PLC: non usarlo mai per funzioni di sicurezza.

## Errori tipici

- Reset fatto dal PLC al posto del pulsante: non è ammesso come reset di sicurezza.
- Un solo canale collegato e l'altro ponticellato: il modulo funziona ma la
  categoria scende.
- Retroazione dei contattori dimenticata.
- Segnale di sicurezza preso dal contatto ausiliario NC.

## Schneider Preventa XPS-AC (e simili)

I simboli Schneider erano già in libreria (Schneider Electric, Preventa,
moduli di sicurezza). XPS-AC, XPS-AF e XPS-BC ora hanno i morsetti nominati.

L'XPS-AC si collega in modo diverso dai Pizzato CS AR:

- **Fungo sull'alimentazione:** non ci sono ingressi S11/S12. I contatti NC
  dell'arresto di emergenza stanno in serie all'alimentazione su A1/A2.
  Schneider raccomanda lo schema con due contatti NC.
- **Start e retroazione:** tra Y1 e Y2, pulsante di start in serie ai
  contatti NC dei contattori esterni. Start automatico: ponte Y1-Y2.
  Non ha lo start monitorato.
- **Uscite:** 3 NA di sicurezza (13-14, 23-24, 33-34). Y43-Y44 è un'uscita
  statica di sola segnalazione, non di sicurezza.
- **Livello:** fino a PL e, categoria 3, SIL CL 3. Per la categoria 4 serve
  un modulo con ingressi a due canali (XPS-AF, oppure un CS AR).

Fonte per l'XPS-AC: un riassunto di terze parti del foglio istruzioni, non
il documento Schneider originale. Controlla il foglio dell'articolo esatto.
