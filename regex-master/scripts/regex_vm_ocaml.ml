type ast =
  | AChar of char
  | AAny
  | ACat of ast * ast
  | AAlt of ast * ast
  | AStar of ast
  | APlus of ast
  | AQmark of ast
  | AEmpty

type parser = {
  s : string;
  mutable i : int;
}

let peek p = if p.i >= String.length p.s then None else Some p.s.[p.i]
let take p =
  let c = peek p in
  Option.iter (fun _ -> p.i <- p.i + 1) c;
  c

let is_atom_start = function
  | None | Some ')' | Some '|' -> false
  | _ -> true

let rec parse_expr p =
  let left = parse_term p in
  parse_expr_tail p left

and parse_expr_tail p left =
  match peek p with
  | Some '|' ->
      ignore (take p);
      let right = parse_term p in
      parse_expr_tail p (AAlt (left, right))
  | _ -> left

and parse_term p =
  let rec loop acc =
    if is_atom_start (peek p) then
      let f = parse_factor p in
      let acc = match acc with None -> Some f | Some a -> Some (ACat (a, f)) in
      loop acc
    else acc
  in
  match loop None with None -> AEmpty | Some a -> a

and parse_factor p =
  let base = parse_atom p in
  let rec quant a =
    match peek p with
    | Some '*' -> ignore (take p); quant (AStar a)
    | Some '+' -> ignore (take p); quant (APlus a)
    | Some '?' -> ignore (take p); quant (AQmark a)
    | _ -> a
  in
  quant base

and parse_atom p =
  match take p with
  | Some '(' ->
      let e = parse_expr p in
      begin match take p with
      | Some ')' -> e
      | _ -> failwith "missing )"
      end
  | Some '.' -> AAny
  | Some '\\' ->
      begin match take p with
      | Some c -> AChar c
      | None -> failwith "dangling escape"
      end
  | Some (')' | '|' | '*' | '+' | '?') -> failwith "unexpected metachar"
  | Some c -> AChar c
  | None -> failwith "unexpected end"

let parse_regex s =
  let p = { s; i = 0 } in
  let ast = parse_expr p in
  if p.i <> String.length p.s then failwith "trailing pattern";
  ast

type op =
  | IChar of char * int
  | IAny of int
  | ISplit of int * int
  | IJmp of int
  | IMatch

type patch = int * [ `X | `Y ]
type frag = { start : int; out : patch list }

let prog : op array ref = ref [||]

let emit ins =
  let old = !prog in
  let n = Array.length old in
  let out = Array.make (n + 1) IMatch in
  Array.blit old 0 out 0 n;
  out.(n) <- ins;
  prog := out;
  n

let patch_field pc field target =
  let old = !prog in
  old.(pc) <-
    match old.(pc), field with
    | IChar (c, _), `X -> IChar (c, target)
    | IAny _, `X -> IAny target
    | IJmp _, `X -> IJmp target
    | ISplit (_, y), `X -> ISplit (target, y)
    | ISplit (x, _), `Y -> ISplit (x, target)
    | _ -> failwith "invalid patch"

let patch outs target = List.iter (fun (pc, f) -> patch_field pc f target) outs

let rec compile = function
  | AEmpty ->
      let i = emit (IJmp (-1)) in
      { start = i; out = [ (i, `X) ] }
  | AChar c ->
      let i = emit (IChar (c, -1)) in
      { start = i; out = [ (i, `X) ] }
  | AAny ->
      let i = emit (IAny (-1)) in
      { start = i; out = [ (i, `X) ] }
  | ACat (a, b) ->
      let fa = compile a in
      let fb = compile b in
      patch fa.out fb.start;
      { start = fa.start; out = fb.out }
  | AAlt (a, b) ->
      let fa = compile a in
      let fb = compile b in
      let i = emit (ISplit (fa.start, fb.start)) in
      { start = i; out = fa.out @ fb.out }
  | AStar a ->
      let fa = compile a in
      let i = emit (ISplit (fa.start, -1)) in
      patch fa.out i;
      { start = i; out = [ (i, `Y) ] }
  | APlus a ->
      let fa = compile a in
      let i = emit (ISplit (fa.start, -1)) in
      patch fa.out i;
      { start = fa.start; out = [ (i, `Y) ] }
  | AQmark a ->
      let fa = compile a in
      let i = emit (ISplit (fa.start, -1)) in
      { start = i; out = fa.out @ [ (i, `Y) ] }

let addthread acc seen pc =
  let rec go acc seen pc =
    if pc < 0 || pc >= Array.length !prog || seen.(pc) then acc
    else begin
      seen.(pc) <- true;
      match (!prog).(pc) with
      | IJmp x -> go acc seen x
      | ISplit (x, y) -> go (go acc seen x) seen y
      | _ -> pc :: acc
    end
  in
  go acc seen pc

let full_match start text =
  let rec step clist idx =
    if idx = String.length text then
      List.exists (fun pc -> match (!prog).(pc) with IMatch -> true | _ -> false) clist
    else
      let c = text.[idx] in
      let seen = Array.make (Array.length !prog) false in
      let nlist =
        List.fold_left
          (fun acc pc ->
             match (!prog).(pc) with
             | IChar (d, x) when c = d -> addthread acc seen x
             | IAny x -> addthread acc seen x
             | _ -> acc)
          [] clist
      in
      step nlist (idx + 1)
  in
  let seen0 = Array.make (Array.length !prog) false in
  let clist = addthread [] seen0 start in
  step clist 0

let dump_prog () =
  Array.iteri
    (fun i ins ->
       match ins with
       | IChar (c, x) -> Printf.printf "%03d: CHAR %C -> %d\n" i c x
       | IAny x -> Printf.printf "%03d: ANY -> %d\n" i x
       | IJmp x -> Printf.printf "%03d: JMP %d\n" i x
       | ISplit (x, y) -> Printf.printf "%03d: SPLIT %d %d\n" i x y
       | IMatch -> Printf.printf "%03d: MATCH\n" i)
    !prog

let () =
  if Array.length Sys.argv <> 3 then begin
    Printf.eprintf "usage: %s <regex> <text>\n" Sys.argv.(0);
    exit 2
  end;
  let re = Sys.argv.(1) in
  let txt = Sys.argv.(2) in
  let ast = parse_regex re in
  let f = compile ast in
  let m = emit IMatch in
  patch f.out m;
  dump_prog ();
  Printf.printf "result: %s\n" (if full_match f.start txt then "MATCH" else "NO MATCH")
