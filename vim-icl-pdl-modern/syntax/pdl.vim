" Copyright 2026 The ICL Toolsets Authors. SPDX-License-Identifier: MIT
" IEEE 1687-2014 clauses 7-8: extend the editor's Tcl runtime, never ICL syntax.
if exists('b:current_syntax')
  finish
endif
runtime! syntax/tcl.vim
unlet! b:current_syntax
let s:save_cpo = &cpo
set cpo&vim
syntax case match

" IEEE 7.6(k). Only the first word of a command is a PDL verb. A Tcl
" substitution may have consumed the opening bracket before this match.
" Vim keyword boundaries split Tcl words such as iRead-other, iRead::f
" and iRead$mode. Require the entire literal command up to its delimiter.
let s:wordEnd = '\%([];}"[:space:]]\|\\\=$\)'
" Share the fixed vocabulary with literal list expansions below. The last
" seven actions are Tessent Shell or generated-file spellings.
let s:actions = 'iPDLLevel iProcsForModule iUseProcNameSpace iPrefix'
      \ . ' iReset iRead iWrite iScan iOverrideScanInterface iApply iClock'
      \ . ' iClockOverride iRunLoop iMerge iTake iRelease iNote iState'
      \ . ' iGetReadData iGetMiscompares iGetStatus iSetFail'
      \ . ' iForcePort iComparePort iPulseClock iSuspendPdlRetargeting'
      \ . ' iResumePdlRetargeting iEvent iGoToTapState'
let s:action = '\%(' . join(split(s:actions), '\|') . '\)'
let s:definition = 'i\%(Top\)\=Proc'
let s:dispatch = [[s:action, 'pdlArguments'], ['iCall', '@pdlProcName skipwhite'],
      \ [s:definition, '@pdlDefinition skipwhite']]
" Only known, complete command words may take a quote from Tcl.
let s:verb = '\%(' . s:action . '\|iCall\|' . s:definition . '\)'
let s:literal = '\%(i[A-Z]\w*\|{' . s:verb . '}\|"' . s:verb . '"\)' . s:wordEnd
" Global Tcl builtins have the same argument roles. A user namespace
" or a qualified PDL name must not enable these rules.
let s:global = '\%(::\+\)\='
let s:tclStart = '\%(^\|[;{[]\)[[:space:]]*' . s:global
let s:list = '\[' . s:global . 'list'
" Anchor on the verb already colored by Tcl. Searching backwards from
" every [list would rescan the whole line for ordinary data lists.
execute 'syntax match pdlStart transparent /\%#=1eval\%(' . s:tclStart . 'eval\)\@<=[[:space:]]\+' . s:list . '[[:space:]]\+\ze' . s:literal
      \ . '/lc=4 contains=tclCommand nextgroup=pdlCommand,pdlWrappedVerb'
" The substitution region has consumed the bracket needed by Tcl's
" string opener. A known quoted PDL command still takes precedence below.
syntax region tclString contained start=/\%#=1"\%(\["\)\@2<=/ skip=/\\./ end=/"/
      \ contains=@tclSpecialC,@tclVarRefC,tclEmbeddedStatement,@Spell containedin=pdlSubstitution
" Anchor the first command separately. lc=1 checks a single delimiter
" already consumed by Tcl without a lookbehind at every byte.
let s:dispatchVerb = '[[:space:]]*\ze' . s:literal
let s:next = ' nextgroup=pdlCommand,pdlWrappedVerb containedin=tclEmbeddedStatement'
execute 'syntax match pdlStart transparent /\%#=1^' . s:dispatchVerb . '/' . s:next
execute 'syntax match pdlStart transparent /\%#=1[;{[]' . s:dispatchVerb . '/lc=1' . s:next
unlet s:dispatchVerb s:next
let s:command = s:verb . s:wordEnd . '\@='
unlet s:verb
execute 'syntax keyword pdlCommand contained nextgroup=pdlArguments ' . s:actions
syntax keyword pdlCommand contained iCall nextgroup=@pdlProcName skipwhite
syntax keyword pdlCommand contained iProc iTopProc nextgroup=@pdlDefinition skipwhite
syntax cluster pdlDefinition contains=pdlDefName,pdlDefContinue
syntax match pdlDefContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlDefinition skipwhite skipnl
syntax cluster pdlProcName contains=pdlProcedure,pdlProcContinue,pdlDynamic
" A computed or quoted procedure name is itself a Tcl argument.
syntax match pdlDynamic contained transparent /\ze[{$"[]/ nextgroup=pdlArguments
" Preserve Tcl's whitespace-sensitive quote and expansion openers.
syntax match pdlDynamic contained transparent /\ze[[:space:]]\+\%({\*}\S\|"\%([^"\\]\|\\.\)*"\)/ nextgroup=pdlArguments
let s:scalar = '\a\w*'
let s:proc = '\%(' . s:scalar . '\.\)*' . s:scalar . '\%(::' . s:scalar . '\)\='
execute 'syntax match pdlDynamic contained transparent /{' . s:proc . '}/ contains=pdlProcedure nextgroup=pdlArguments'
" Keep substitutions in a computed name and the following PDL arguments.
syntax match pdlDynamic contained transparent /\%#=1\a[[:alnum:]_.:]*/ contains=NONE nextgroup=pdlArguments
syntax match pdlProcContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlProcName skipwhite skipnl
" Reuse Tcl's continuation highlight. A continued argument is still data,
" while a continuation after a command separator still expects a verb.
syntax match pdlArgContinue transparent /\%#=1\\\@1<!\%(\\\\\)*\\$/ contains=tclLineContinue
      \ nextgroup=pdlContinuedWord,pdlArgContinue skipwhite skipnl
syntax match pdlStart transparent /\%#=1\%(^\|[;{[]\@1<=\)\@>\s*\\$/ contains=tclLineContinue
      \ nextgroup=pdlStart,tclComment skipnl containedin=tclEmbeddedStatement
syntax match pdlContinuedWord contained transparent /i[A-Z]\w*/ contains=NONE
syntax match pdlContinuedWord contained transparent /[[:space:]]\+"/ contains=tclString
execute 'syntax match pdlProcedure contained nextgroup=pdlArguments /\%#=1\<' . s:proc . '\ze' . s:wordEnd . '/'
" Calls accept braced values. Only declarations introduce a script body.
execute 'syntax match pdlDefName contained transparent /\<' . s:scalar . '\ze' . s:wordEnd . '/'
      \ . ' contains=pdlProcedure nextgroup=@pdlArgs skipwhite'
unlet s:scalar
" A braced procedure name is literal, including Tcl and PDL keywords.
syntax match pdlDefName contained transparent /{[A-Za-z][A-Za-z0-9_]*}/
      \ contains=pdlProcedure nextgroup=@pdlArgs skipwhite
" A literal expansion may supply the name, formal list and body together.
" Hand the first actual word back to the normal declaration rules.
syntax match pdlDefName contained transparent /[[:space:]]\+{\*}\ze\$/ contains=tclExpand nextgroup=@pdlDefinition
syntax match pdlDefName contained transparent /[[:space:]]\+{\*}{/ contains=tclExpand nextgroup=@pdlDefinition skipwhite
" Tcl can supply the procedure name or its arguments without changing the body.
syntax match pdlDefName contained transparent /\%#=1\%(\a\w*\)\=\$\S\+/ contains=tclVarRef nextgroup=@pdlArgs skipwhite
syntax cluster pdlArgs contains=pdlArgList,pdlQuotedArgs,pdlDefaultStart,pdlComputedArgs,pdlListContinue
syntax match pdlListContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlArgs skipwhite skipnl
syntax match pdlArgList contained transparent /\$\S\+/ contains=tclVarRef nextgroup=@pdlBody skipwhite
" Keep the preceding space so Tcl recognizes the opening quote.
syntax match pdlDefName contained transparent /[[:space:]]\+"\%([^"\\]\|\\.\)*"/ contains=tclString nextgroup=@pdlArgs skipwhite
syntax match pdlQuotedArgs contained transparent /[[:space:]]\+"\%([^"\\]\|\\.\)*"/ contains=tclString nextgroup=@pdlBody skipwhite
syntax match pdlArgList contained transparent /[[:space:]]\+{\*}\ze\S/ contains=tclExpand nextgroup=pdlArgList,pdlArgOpen
syntax match pdlArgOpen contained transparent /{/ nextgroup=pdlArgList,pdlQuotedArgs,pdlDefaultStart,pdlSingleArg skipwhite
syntax match pdlSingleArg contained transparent /[A-Za-z][A-Za-z0-9_]*/ contains=NONE nextgroup=@pdlBody skipwhite
" The child extends the opener through the matching bracket. Only the
" outer field advances to the next part of the declaration.
syntax match pdlDefName contained transparent /\%(\a\w*\)\=\[/ contains=pdlSubstitution nextgroup=@pdlArgs skipwhite
syntax match pdlComputedArgs contained transparent /\[/ contains=pdlSubstitution nextgroup=@pdlBody skipwhite
syntax region pdlSubstitution contained transparent start=/\[/ skip=/\\\_./ end=/\]/ end=/$/
      \ contains=TOP containedin=pdlSubstitution
" Origen e22 permits an omitted formal list. Require a separate body
" after simple formals, so a first statement like iNote {hello world}
" stays executable. A {name {value}} pair can itself contain nested data.
let s:flat = '{\%(\_[^{}\\]\|\\\_.\)*}'
" Most formal lists have at most one braced value per pair. Match those
" directly and reserve recursive regions for deeper defaults.
let s:pair = '{\%(\_[^{}\\]\|\\\_.\|' . s:flat . '\)*}'
let s:braced = '{\%(\_[^{}\\]\|\\\_.\|' . s:pair . '\)*}'
let s:body = '\%([[:space:]]\|\\\n\)\+[{$"[]'
" Inspect the end of the list when a leading word could be an Origen
" command. Counting the nested delimiters is left to the region.
let s:defaults = '{\_s*\%({\_s*[A-Za-z]\w*\_s\|'
      \ . '\%([A-Za-z]\w*\_s\+\)\+{\_s*[A-Za-z]\w*\_s\+{'
      \ . '\%([^}]*$\|.*}\_s*}' . s:body . '\)\)'
execute 'syntax match pdlDefaultStart contained transparent /' . s:defaults . '/me=s+1'
      \ . ' contains=pdlDefaults nextgroup=@pdlBody skipwhite'
syntax region pdlDefaults contained transparent keepend extend start=/{/ skip=/\\./ end=/}/
      \ contains=pdlDefaults,tclNumber,tclLineContinue,tclString,tclVarRef
" Q01. With two explicit fields left, a preceding expansion has to be
" empty. With one field left it can supply the formals itself.
execute 'syntax match pdlArgList contained transparent /[[:space:]]\+{\*}\$\S\+\ze\s\+\%(' . s:defaults . '\|' . s:braced . s:body . '\)/'
      \ . ' contains=tclExpand,tclVarRef nextgroup=@pdlArgs skipwhite'
execute 'syntax match pdlArgList contained transparent /' . s:braced . '}\=\ze' . s:body . '/'
      \ . ' contains=tclNumber,tclLineContinue,tclString,tclVarRef nextgroup=@pdlBody skipwhite'
unlet s:pair s:defaults s:body
syntax cluster pdlBody contains=pdlBodyContinue,tclComment,pdlQuotedBody
syntax match pdlQuotedBody contained transparent /[[:space:]]\+"\%([^"\\]\|\\.\)*"/ contains=tclString
syntax match pdlBodyContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlBody skipwhite skipnl

" Braced Tcl data can contain command spellings, nested braces and newlines.
" Suppress PDL starts while retaining the editor's native Tcl syntax groups.
" Match the verb once. lc skips the word already colored by Tcl and
" pdlLiteralWord then walks the arguments without rescanning the line.
" A quote, escape or substitution can protect a semicolon before a
" braced argument. Let the word rules handle those boundaries.
let s:quoted = '"\%([^"\\]\|\\.\)*"'
" A final, flat substitution cannot precede another braced argument.
" Leave it to Tcl. Nested brackets still use the recursive region.
" Never treat a protected closing bracket as the end of the command.
let s:last = '\%([^][{}"\\]*\%({[^][{}\\]*}\s*\)\=\]\s*\%([];}]\|$\)\)\@!'
let s:data = '[^][;{}"\\]*\%(\%(' . s:quoted . '\|\\.\)[^][;{}"\\]*\)*\%({\|\[' . s:last . '\)'
for s:verb in ['set', 'append', 'lappend', 'return', 'puts', 'list']
  " In set name [command] the substitution is already the last argument.
  let s:guard = s:verb ==# 'set' ? '\%([^][;{}"\\[:space:]]\+\s\+\[\)\@!' : ''
  execute 'syntax match pdlLiteralStart transparent /\%#=1' . s:verb
        \ . '\%(' . s:tclStart . s:verb . '\)\@<=\ze[[:space:]]' . s:guard . s:data . '/lc=' . strlen(s:verb)
        \ . ' containedin=tclEmbeddedStatement nextgroup=pdlLiteralWord'
endfor
unlet s:verb s:guard
" Only data operations. Commands such as dict for and dict update run scripts.
execute 'syntax match pdlLiteralStart transparent /\%#=1dict\%(' . s:tclStart . 'dict\)\@<=\ze\s\+'
      \ . '\%(create\|set\|get\|lappend\|append\|exists\|keys\|values\|remove\|replace\|unset\|merge\|size\|info\|incr\)\>'
      \ . s:data . '/lc=4 containedin=tclEmbeddedStatement nextgroup=pdlLiteralWord'
unlet s:data s:last
" In an expression the first quoted word is data. Start at the Tcl
" keyword so a long sequence of commands stays local.
for s:verb in ['if', 'elseif', 'while', 'expr']
  execute 'syntax match pdlLiteralStart transparent /\%#=1\<' . s:verb
        \ . '[[:space:]]\+{[[:space:]]*\%("i[A-Z]\w*"\|{i[A-Z]\w*}\)/lc=' . strlen(s:verb)
        \ . ' contains=TOP,pdlStart,pdlLiteralStart containedin=tclEmbeddedStatement'
endfor
" Recognize a leading comment in a braced control body without
" mistaking consecutive braced arguments for a script.
for s:verb in ['if', 'elseif', 'while']
  let s:prefix = s:verb ==# 'elseif' ? '}\s\+' : s:tclStart
  let s:then = s:verb ==# 'while' ? '' : '\%(then\s\+\)\='
  execute 'syntax match pdlStart transparent /\%#=1' . s:verb . '\%(' . s:prefix . s:verb . '\)\@<='
        \ . '\s\+' . s:braced . '\s\+' . s:then . '\ze{\s*#/lc=' . strlen(s:verb)
        \ . ' contains=TOP nextgroup=tclComment'
endfor
unlet s:verb s:prefix s:then
" After a multiline branch the closing brace can start a line by itself.
let s:branch = '\%(' . s:tclStart . 'if\|}\s\+elseif\)\s\+' . s:braced . '\s\+\%(then\s\+\)\=' . s:braced
execute 'syntax match pdlStart transparent /\%#=1else\%(\%(^\s*}\|' . s:branch . '\)\s\+else\)\@<='
      \ . '\s\+\ze{\s*#/lc=4 nextgroup=tclComment'
unlet s:branch
" The right operand of a comparison can also be a literal PDL name.
syntax match pdlLiteralStart transparent /\%#=1\<\%(eq\|ne\|in\|ni\)\>\s*{i[A-Z]\w*}/
      \ contains=TOP,pdlStart,pdlLiteralStart containedin=tclEmbeddedStatement
" A Tcl switch list alternates literal patterns and executable bodies.
" Consume options and the subject, then follow one pair at a time.
let s:word = '\%(' . s:quoted . '\|\%([^][;{}"\\[:space:]]\|\\.\)\+\)'
let s:head = 'syntax match pdlLiteralStart transparent /\%#=1switch\%(' . s:tclStart . 'switch\)\@<=\s\+'
let s:opts = '\%(-\%(-\|exact\|glob\|regexp\|nocase\|\%(matchvar\|indexvar\)\s\+\w\+\)\s\+\)*'
let s:cases = ' nextgroup=pdlCasePattern skipwhite skipnl skipempty'
execute s:head . s:opts . '\%(' . s:braced . '\|' . s:word . '\)\s\+{/lc=6'
      \ . ' contains=TOP,pdlStart,pdlLiteralStart containedin=tclEmbeddedStatement' . s:cases
" A simple variable subject only needs Tcl variable highlighting.
execute s:head . '\%(--\s\+\)\=\$\a\w*\s\+{/lc=6 contains=tclVarRef containedin=tclEmbeddedStatement' . s:cases
" Let the substitution close its own nested brackets before taking the list.
execute s:head . s:opts . '\ze\[/lc=6 contains=TOP containedin=tclEmbeddedStatement nextgroup=pdlCaseSubject'
syntax match pdlCaseSubject contained transparent /\[/ contains=pdlSubstitution nextgroup=pdlCaseOpen skipwhite
execute 'syntax match pdlCaseOpen contained transparent /{/' . s:cases
" Inside the list a glob class or semicolon is part of the pattern.
let s:pattern = '\%(' . s:braced . '\|' . s:quoted . '\|\%([^{}"\\[:space:]]\|\\.\)\+\)'
execute 'syntax match pdlCasePattern contained transparent keepend /\%#=1' . s:pattern . '/'
      \ . ' contains=tclNumber,tclVarRef,tclLabel,pdlCaseString nextgroup=pdlCaseBody skipwhite skipnl skipempty'
" Quoted words must end at their closing quote. Braced scripts can
" contain nested values that extend past the first closing brace.
execute 'syntax match pdlCaseBody contained transparent keepend /' . s:word . '/'
      \ . ' contains=TOP nextgroup=pdlCasePattern skipwhite skipnl skipempty'
" Only the opening brace of a script can introduce a leading comment.
syntax match pdlCaseBody contained transparent /{/ contains=tclComment nextgroup=pdlCaseScript skipnl
execute 'syntax match pdlCaseScript contained transparent /\%#=1' . strpart(s:braced, 1) . '/'
      \ . ' contains=TOP nextgroup=pdlCasePattern skipwhite skipnl skipempty'
syntax match pdlCaseString contained /"\%([^"\\]\|\\.\)*"/
highlight default link pdlCaseString tclString
execute 'syntax match pdlCaseBody contained transparent keepend /\%#=1\%(' . s:command . '\|"\s*' . s:command
      \ . '\%([^"\\]\|\\.\)*"\)/ contains=pdlCommand nextgroup=pdlCasePattern skipwhite skipnl skipempty'
" A single literal PDL command needs only its own argument rules.
execute 'syntax match pdlCaseBody contained transparent keepend /\%#=1{\s*' . s:command . '[^][;{}"\\]*}/'
      \ . ' contains=pdlCommand' . s:cases
unlet s:head s:opts s:word s:quoted s:pattern s:cases
" Each foreach/lmap variable list is followed by data. A Tcl proc has
" one name and one formal list. Leave the final script executable.
let s:pair = '[[:space:]]\+\%({[^{}]*}\|[^][{};[:space:]]\+\)[[:space:]]\+\ze\%({\|\$\w\)'
for s:verb in ['foreach', 'lmap', 'proc']
  let s:field = s:verb ==# 'proc' ? 'pdlFormals' : 'pdlLoopList'
  execute 'syntax match pdlLiteralStart transparent /\%#=1' . s:verb
        \ . '\%(' . s:tclStart . s:verb . '\)\@<=' . s:pair . '/lc=' . strlen(s:verb)
        \ . ' contains=TOP,pdlStart,pdlLiteralStart containedin=tclEmbeddedStatement nextgroup=' . s:field
endfor
execute 'syntax match pdlLoopVars contained transparent /' . s:pair . '/'
      \ . ' contains=TOP,pdlStart,pdlLiteralStart nextgroup=pdlLoopList'
unlet s:verb s:field s:pair
" In a substitution Tcl owns the brackets. Check the space after list
" here so eval takes precedence over the ordinary list data rule.
execute 'syntax match pdlStart contained transparent /\%#=1list\%(\%(^\|[;{[]\)[[:space:]]*'
      \ . '\%({\*}\|' . s:global . 'eval[[:space:]]\+\)' . s:list . '\)\@<=[[:space:]]\+\ze' . s:literal
      \ . '/lc=4 contains=NONE nextgroup=pdlCommand,pdlWrappedVerb containedin=tclEmbeddedStatement'
unlet s:tclStart
" K04 and T11. An expansion in argument position supplies data. At command
" position an empty list leaves the next word in charge, and a nonempty
" literal list may be followed by additional arguments.
syntax match pdlLiteralStart transparent /\%#=1[[:space:]]{\*}\ze{/ contains=tclExpand nextgroup=pdlLiteral
syntax match pdlStart transparent /\%#=1\%(^\|[;{[]\@1<=\)\@>\s*{\*}\ze[{"[]/
      \ contains=tclExpand nextgroup=pdlListCommand,pdlEmpty containedin=tclEmbeddedStatement
execute 'syntax match pdlEmpty contained transparent /{}[[:space:]]\+\ze' . s:literal
      \ . '/ nextgroup=pdlCommand,pdlWrappedVerb'
" Keep the closing quote of an unknown list command out of the next line.
syntax match pdlListCommand contained transparent /"\s*i[A-Z]\w*\%([^"\\]\|\\\_.\)*"/
      \ contains=tclLineContinue,tclVarRef,tclEmbeddedStatement
" A list that supplies arguments can also be followed by more arguments.
" Only recognized commands switch on PDL option and number highlighting.
" The wrappers differ, but dispatch depends on how many words they
" supply. A complete prefix resumes at the next field of the command.
" When a nested substitution supplies a list item, let Tcl read it.
execute 'syntax match pdlListCommand contained transparent /' . s:list . '[[:space:]]\+\ze' . s:literal
      \ . '/ contains=tclCommand nextgroup=pdlCommand,pdlWrappedVerb'
for [s:open, s:close, s:char] in [['{\s*', '}', '[^{}\\]'], ['"\s*', '"', '[^"\\]'], [s:list . '[[:space:]]\+', '\]', '[^][\\]']]
  let s:start = 'syntax match pdlListCommand contained transparent /' . s:open
  let s:end = s:close . '/ contains=pdlCommand,tclCommand,tclLineContinue,tclNumber nextgroup='
  execute s:start . s:command . '\%(' . s:char . '\|\\\_.\)*' . s:end . 'pdlListTail,pdlArguments'
  " Stop argument matching at a single-line list's closing quote.
  if s:close ==# '"'
    execute s:start . s:command . '[^"\\]*' . s:end . 'pdlListTail,pdlArguments keepend'
  endif
  " keepend on longer lists would cut off backslash-newline arguments.
  execute s:start . 'iCall\s*' . s:end . '@pdlProcName skipwhite keepend'
  execute s:start . s:definition . '\s*' . s:end . '@pdlDefinition skipwhite'
  execute s:start . s:definition . '\s\+[A-Za-z]\w*\s*' . s:end . '@pdlArgs skipwhite'
endfor
" In {*}{{iCall} read ...} the inner brace ends only the command word.
" A second brace immediately after the first closes a one-item list.
for [s:word, s:next] in s:dispatch
  let s:wrapped = '\%({' . s:word . '}\|"' . s:word . '"\)'
  execute 'syntax match pdlWrappedVerb contained transparent keepend /' . s:wrapped
        \ . '/ contains=pdlCommand nextgroup=' . s:next
  " A one-item [list] can leave the next argument outside the brackets.
  execute 'syntax match pdlListCommand contained transparent /' . s:list . '[[:space:]]\+' . s:wrapped
        \ . '[[:space:]]*\]/ contains=tclCommand,pdlWrappedVerb nextgroup=' . s:next
  execute 'syntax match pdlListCommand contained transparent /{\s*{' . s:word . '}}\=/ contains=pdlCommand nextgroup=' . s:next
  execute 'syntax match pdlBracedVerb contained transparent /{' . s:word . '}/ contains=pdlCommand nextgroup=' . s:next
endfor
execute 'syntax match pdlListCommand contained transparent /{\s*{' . s:command . '}\s\+[^{}]*}/'
      \ . ' contains=pdlBracedVerb nextgroup=pdlListTail,pdlArguments'
unlet s:literal s:actions s:action s:definition s:dispatch s:command s:word s:next s:wrapped s:open s:close s:char s:start s:end
" Only start a recursive list before another opening brace. An unfinished
" shallow list must not conceal the next line of PDL while editing.
let s:nested = '\%([^{}]*\n\%(\s*i[A-Z]\)\@!\)*[^{}]*{'
for [s:group, s:next] in [['pdlLoopList', ' nextgroup=pdlLoopVars'], ['pdlFormals', '']]
  let s:start = 'syntax match ' . s:group . ' contained transparent /'
  execute s:start . '{\ze' . s:nested . '/ contains=pdlNestedData' . s:next
  " Match shallow lists in one pass before falling back to nested regions.
  execute s:start . s:braced . '/ contains=TOP,pdlStart,pdlLiteralStart' . s:next
endfor
unlet s:group s:next s:start
syntax match pdlLoopList contained transparent /\$\w\+/ contains=tclVarRef nextgroup=pdlLoopVars
syntax region pdlNestedData contained transparent keepend extend start=/{/ skip=/\\./ end=/}/
      \ contains=TOP,pdlStart,pdlLiteralStart containedin=pdlNestedData
syntax region pdlLiteral contained transparent keepend extend start=/{/ skip=/\\./ end=/}/
      \ contains=TOP,pdlStart,pdlLiteralStart containedin=pdlLiteral
      \ nextgroup=pdlLiteralWord
" A brace can consume the byte needed by Tcl's string opener. Inside
" literal data keep Tcl's colors but suppress executable PDL substitutions.
syntax region tclString contained start=/\%#=1"\%({"\)\@2<=/ skip=/\\./ end=/"/
      \ contains=@tclSpecialC,@tclVarRefC,pdlLiteralBracket,@Spell containedin=pdlLiteral,pdlNestedData,pdlLoopList,pdlFormals
" A quoted bracket expression can itself contain braced arguments. Restrict
" this override to complete strings with brackets in braced data.
let s:quoted = '"\%([^"[{}\\]\|\\.\|' . s:braced . '\)*\[\%([^"{}\\]\|\\.\|' . s:braced . '\)*"'
" Only regions need to skip past inner braces. Extending a fixed-length
" match such as pdlValueString would discard its closing boundary.
for s:context in ['extend containedin=pdlLiteral,pdlNestedData,pdlDefaults,pdlValue',
      \ 'containedin=pdlLoopList,pdlFormals,pdlArgList,pdlValueString']
  execute 'syntax match pdlLiteralString contained keepend /\%#=1' . s:quoted
        \ . '/ contains=@tclSpecialC,@tclVarRefC,pdlLiteralBracket,@Spell ' . s:context
endfor
unlet s:quoted s:context
highlight default link pdlLiteralString tclString
syntax region pdlLiteralBracket contained start=/\[/ end=/\]/
      \ contains=tclCommand,tclNumber,tclLineContinue,tclVarRef,tclString,pdlLiteralBracket
highlight default link pdlLiteralBracket tclEmbeddedStatement
" Carry list context forward without searching back to the command. Leave
" the space before a quoted word available for Tcl's string opener.
syntax match pdlLiteralWord contained transparent /[[:space:]]\+\%({\*}\)\=\ze{/ contains=tclExpand nextgroup=pdlLiteral
syntax match pdlLiteralWord contained transparent /[[:space:]]\+\%(\%([^][;{}"\\[:space:]]\|\\.\)\+\|${[^}]*}\|"\%([^"\\]\|\\.\)*"\)\ze[[:space:]]/
      \ contains=TOP,pdlStart,pdlLiteralStart nextgroup=pdlLiteralWord

" A complete command substitution supplies one value in an ordinary list.
syntax match pdlLiteralWord contained transparent /[[:space:]]\+\[/
      \ contains=pdlSubstitution nextgroup=pdlLiteralWord

" Batch plain list items to limit syntax restarts and regex stack usage.
" More complex words still use the recursive region above.
syntax match pdlLiteralWord contained transparent keepend /\%#=1\%([[:space:]]\+\%({\w\+}\|\w\+[[:space:]]\@=\)\)\{1,128}/
      \ contains=TOP,pdlStart,pdlLiteralStart nextgroup=pdlLiteralWord

" Share argument rules between direct and expanded words. Listing
" them here avoids testing each rule inside unrelated Tcl groups.
syntax cluster pdlWords contains=tclNumber,tclString,pdlValue,pdlOption,pdlOptionWord,pdlIndex
" Only a PDL command introduces PDL options and literals. Tcl handles quoting,
" ordinary numbers, variables and nested bracket substitutions in its arguments.
syntax region pdlArguments contained transparent start=/\%#=1[[:space:]]\|\ze[{$"[]\|\ze\\$/ end=/\ze[;}\]]\|$/
      \ contains=@pdlWords,tclVarRef,tclEmbeddedStatement,tclSpecial,pdlArgContinue,pdlEscape,pdlExpansion
" When an expanded list supplies the command, its last item can select
" the first value outside the list. Resume ordinary arguments after it.
syntax match pdlListTail contained transparent /[[:space:]]\+[^];}[:space:]]/
      \ contains=pdlAfterExpansion,pdlArguments nextgroup=pdlArguments
" Start at the verb so ordinary words inside long notes are skipped.
" The pattern already verifies decimal ranges. Let Tcl color their digits
" directly without starting a second match for every bracket pair.
for s:verb in ['iRead', 'iWrite']
  execute 'syntax match pdlArguments contained transparent /\%#=1' . s:verb
        \ . '\s\+[A-Za-z][[:alnum:]_.]*\%(\[\d\+\%(:\d\+\)\=\]\)\=\%(\s\+\w\+\)\=\s*\ze\%([;}\]]\|$\)/lc='
        \ . strlen(s:verb) . ' contains=tclNumber'
endfor
unlet s:verb
" Level 1: only literal lists expanded into a PDL command supply PDL options.
" Keep Tcl's {*} highlight and leave other command substitutions to Tcl.
syntax match tclExpand contained /[\x0b\x0c]{\*}/
syntax match pdlExpansion contained transparent /\%#=1[[:space:]]{\*}\ze\S/ contains=tclExpand nextgroup=pdlExpanded
syntax region pdlExpanded contained transparent matchgroup=Delimiter
      \ start=/{/ end=/}/ end=/\ze\n\s*i[A-Z]/
      \ contains=@pdlWords,tclLineContinue,pdlCallTarget,pdlExpandedValue nextgroup=pdlAfterExpansion
execute 'syntax region pdlExpanded contained transparent matchgroup=Delimiter'
      \ . ' start=/\[\ze' . s:global . 'list\%([][:space:]]\|\\$\)/ end=/\]/ end=/\ze\n\s*i[A-Z]/'
      \ . ' contains=@pdlWords,tclCommand,tclVarRef,tclEmbeddedStatement,tclLineContinue,pdlCallTarget,pdlExpandedValue nextgroup=pdlAfterExpansion'
" Consume escaped backslashes in pairs before Tcl tests for an escaped bracket.
syntax match pdlEscape contained transparent /\\[\\;]/ contains=NONE
" Recurse into braced data. If another command appears before the
" next opening brace, require a balanced word to avoid hiding later
" commands while editing an unfinished note.
execute 'syntax region pdlValue contained transparent keepend extend'
      \ . ' start=/{\ze\%(' . s:nested . '\|' . strpart(s:braced, 1) . '\)/'
      \ . ' skip=/\\./ end=/}/ contains=pdlValue,tclNumber,tclVarRef,pdlValueString'
" A plain single-line value needs no recursive or quoted-word checks.
syntax match pdlValue contained transparent keepend extend /{[^{}"\\]*}/ contains=tclNumber,tclVarRef
" A literal quote cannot conceal a nested brace. Complete quoted words
" containing balanced braces still use the Tcl runtime.
execute 'syntax match pdlValueString contained transparent keepend extend /\s"\%([^"{}\\]\|\\.\|'
      \ . s:flat . '\)*"/ contains=tclString'
unlet s:flat s:braced s:nested
" Match from the separator before the first list item, so Tcl commands
" such as read can also be used as procedure names. Leave later items alone.
let s:opener = '{\*}\%({\|' . s:list . '\)'
let s:call = '\%(^\|[;{[]\)\s*iCall\%([[:space:]]\|\\\n\)\+' . s:opener
" Start at the final byte of { or [list before checking the iCall prefix.
execute 'syntax match pdlCallTarget contained transparent /\%#=1[{t]\%(' . s:opener . '\)\@32<='
      \ . '\%(' . s:call . '\)\@<=[[:space:]]*\%({'
      \ . s:proc . '}\|' . s:proc . '\)\ze' . s:wordEnd . '/lc=1 contains=pdlProcedure'
unlet s:global s:list s:call s:proc
" IEEE 7.5.3 allows numbers and argument references on either side of a
" vector range. Leave scripts with command words or spaces to Tcl.
let s:number = '[0-9][0-9a-fA-FxX]*'
let s:index = '\%(' . s:number . '\|\$[A-Za-z][A-Za-z0-9_]*\)'
" A lone [$cmd] is a Tcl substitution unless attached to a name.
execute 'syntax match pdlIndex contained transparent /\[\%(' . s:number
      \ . '\|\%(\k\[\)\@2<=\$\w\+\|' . s:index . ':' . s:index . '\)\]/'
      \ . ' contains=tclNumber,tclVarRef'
unlet s:index s:number
" A braced single switch is still an option. Longer note text remains data.
syntax match pdlOptionWord contained transparent /{-\w\+}/ contains=pdlOption
syntax keyword pdlConstant STD_1687_2014 contained
" Tcl's hex match can start inside a word. Keep PDL names like reg0xFF
" intact, while a real number still begins at a word boundary.
syntax match pdlNameSuffix contained transparent /\%#=10[xX]\%(\w0[xX]\)\@3<=\w*/
      \ contains=NONE containedin=pdlArguments,pdlArgList,pdlDefaults,pdlValue,pdlExpanded
syntax match pdlNumber contained /\%#=1\<0[xX]\x*[xX][0-9a-fA-FxX]*\>/ containedin=pdlArguments,pdlArgList,pdlDefaults,pdlValue,pdlExpanded,pdlIndex
syntax match pdlNumber contained /\%#=1\<0[bB][01xX]\+\>/ containedin=pdlArguments,pdlArgList,pdlDefaults,pdlValue,pdlExpanded,pdlIndex
" IEEE fractional times and integer times found in vendor patterns.
let s:duration = '\d\+\%(\.\d\+\%(e-\d\+\)\=\)\='
let s:unit = '[afpnum]\=s'
let s:time = s:duration . s:unit
execute 'syntax match pdlNumber contained /\%#=1\<' . s:time . '\>/ containedin=pdlArguments,pdlExpanded'
" The version mark is also a valid scalar. Require the option for both forms.
let s:gap = '\%([[:space:]]\|\\\n\)*'
execute 'syntax match pdlVersionValue contained transparent excludenl /' . s:gap
      \ . '\%(STD_1687_2014\|{STD_1687_2014}\)' . s:wordEnd . '\@=/ contains=tclLineContinue,pdlConstant'
execute 'syntax match pdlTimeValue contained transparent /' . s:gap . '{' . s:time . '}/ contains=tclLineContinue,pdlNumber'
" Tessent also accepts a separate unit. Only the unit adds a new group.
let s:separator = '\%([[:space:]]\|\\\n\)\+'
let s:amount = '\%(' . s:duration . '\|{' . s:duration . '}\|"' . s:duration . '"\|\$\w\+\|\${\w\+}\)'
let s:period = s:amount . s:separator . '\%(' . s:unit . '\|{' . s:unit . '}\)' . s:wordEnd . '\@='
execute 'syntax match pdlPeriodValue contained transparent excludenl /\%#=1' . s:gap . s:period . '/'
      \ . ' contains=tclNumber,tclVarRef,tclString,tclLineContinue,pdlPeriodUnit'
execute 'syntax match pdlPeriodUnit contained /\<' . s:unit . '\>/'
" The write policy may otherwise be an enum, a register or a Tcl boolean.
let s:mode = '\%(auto\|off\|on\)'
execute 'syntax match pdlModeValue contained transparent excludenl /\%#=1' . s:gap
      \ . '\%(' . s:mode . '\|{' . s:mode . '}\)' . s:wordEnd . '\@=/ contains=tclLineContinue,pdlWriteMode'
syntax keyword pdlWriteMode contained auto off on
" Tessent TAP states are ordinary names outside -after and iGoToTapState.
let s:tap = '\%(RESET\|IDLE\|[DI]R\%(SELECT\|CAPTURE\|SHIFT\|EXIT[12]\|PAUSE\|UPDATE\)\)'
let s:pair = s:tap . ':' . s:tap
let s:listGap = '\%(\_[[:space:]]\|\\\n\)\+'
let s:space = '\%(\_[[:space:]]\|\\\n\)*'
" The outer matches have already checked both names.
syntax match pdlTapState contained /\%#=1[A-Z][A-Z12]*/
execute 'syntax match pdlTransitions contained transparent excludenl /\%#=1' . s:gap
      \ . '\%(' . s:pair . '\|{' . s:space . s:pair . '\%(' . s:listGap . s:pair . '\)*' . s:space . '}\)'
      \ . s:wordEnd . '\@=/ contains=tclLineContinue,pdlTapState'
execute 'syntax match pdlArguments contained transparent excludenl /\%#=1iGoToTapState'
      \ . s:separator . '\%(' . s:tap . '\|{' . s:tap . '}\)' . s:wordEnd . '\@=/lc=13'
      \ . ' contains=tclLineContinue,pdlTapState'
unlet s:time s:duration s:unit s:amount s:mode s:tap s:pair s:listGap
let s:options = 'iProcNameSpace sync ir chain stable capture update broadcast'
      \ . ' together source freqMultiplier freqDivider tck sck begin end comment'
      \ . ' status bin hex dec clear quit LastWrittenValue LastReadValue LastMiscompareValue'
let s:tessent = 'end_in_pause persistent skip_model_state_simulation'
      \ . ' error_on_conflict release not_persistent'
execute 'syntax match pdlOption contained excludenl /\%#=1-\%([^{[:space:]]-\)\@2<!\%(' . join(split(s:options . ' ' . s:tessent), '\|')
      \ . '\)' . s:wordEnd . '\@=/'
unlet s:options s:tessent

" Only -si and -so introduce grouped scan data. Leave dynamic values to Tcl.
syntax cluster pdlScanData contains=pdlNumber,tclString,pdlScanContinue,pdlExpansion
" Reject unrelated list items by their first literal character before
" checking which option preceded the expansion. Require a complete split
" period before taking a quoted amount from Tcl.
let s:close = s:gap . '[]}"]'
for [s:option, s:field, s:value] in [['s[io]', '@pdlScanData skipwhite', '[{"]' . s:space . '0'],
      \ ['version', 'pdlVersionValue', '{\=S'], ['time', 'pdlTimeValue', '{\d'],
      \ ['period', 'pdlTimeValue,pdlPeriodValue', '\%({\d\|' . s:period . '\)'],
      \ ['ignore_when_value_already_present', 'pdlModeValue', '{\=[ao]'],
      \ ['after', 'pdlTransitions', '\%({' . s:space . '\)\=[DIR]']]
  " A literal list can supply either the switch or the next argument.
  " Limit the lookbehind to the adjacent switch and expansion delimiter.
  let s:limit = s:field ==# 'pdlModeValue' ? 64 : 32
  let s:typed = '[[:space:]{]\%(-' . s:option . '\|{-' . s:option . '}\|"-' . s:option . '"\)'
  execute 'syntax match pdlAfterExpansion contained transparent /\%#=1\%(' . s:typed
        \ . s:close . '\)\@' . s:limit . '<=\ze' . s:separator . s:value . '/ nextgroup=pdlExpansion,' . s:field
  " lc=1 checks the last character of the consumed { or [list opener.
  execute 'syntax match pdlExpandedValue contained transparent /\%#=1[{t]\%(' . s:typed
        \ . '\%(' . s:close . '\)\=' . s:separator . s:opener . '\)\@' . s:limit . '<=\ze' . s:gap
        \ . s:value . '/lc=1 nextgroup=' . s:field
  " Keep the string color on an exact quoted switch, including its quotes.
  execute 'syntax region pdlOptionWord contained matchgroup=tclString'
        \ . ' start=/\%#=1"\%([^[:space:]{]"\)\@2<!-' . s:option . '\ze"' . s:wordEnd . '/ end=/"/ nextgroup=' . s:field
  execute 'syntax match pdlOptionWord contained transparent /{-' . s:option . '}/'
        \ . ' contains=pdlOption nextgroup=' . s:field
  execute 'syntax match pdlOption contained excludenl /\%#=1-\%([^{[:space:]]-\)\@2<!' . s:option . s:wordEnd
        \ . '\@=/ nextgroup=' . s:field
endfor
unlet s:gap s:close s:wordEnd s:option s:field s:typed s:value s:separator s:opener s:limit s:period
syntax match pdlScanContinue contained transparent /\\$/ contains=tclLineContinue nextgroup=@pdlScanData skipwhite skipnl
syntax match pdlExpansion contained transparent /\%#=1\\\n[[:space:]]*{\*}\ze\S/
      \ contains=tclLineContinue,tclExpand nextgroup=pdlExpanded
let s:scan = s:space . '0\%([bB]\%(' . s:space . '[01xX]\)\+'
      \ . '\|[xX]\%(' . s:space . '[0-9a-fA-FxX]\)\+\)' . s:space
execute 'syntax match pdlNumber contained /{' . s:scan . '}/'
" An unfinished vector should not turn the next PDL command into text.
execute 'syntax match pdlNumber contained /{' . s:scan . '\ze\n\s*i[A-Z]/'
execute 'syntax match pdlNumber contained /\%([\x0b\x0c][[:space:]]*\)\="' . s:scan . '\ze\n\s*i[A-Z]/'
execute 'syntax match pdlNumber contained /\%([\x0b\x0c][[:space:]]*\)\="' . s:scan . '"/'
unlet s:space s:scan
" Tcl Level 1 also separates words with VT and FF. Vim skipwhite
" only handles spaces and tabs. Resume the same field after the gap.
for s:field in ['pdlProcName', 'pdlDefinition', 'pdlArgs', 'pdlBody', 'pdlScanData']
  execute 'syntax cluster ' . s:field . ' add=' . s:field . 'Space'
  execute 'syntax match ' . s:field . 'Space contained transparent /[\x0b\x0c][[:space:]]*\ze\%({\*}\S\)\@![^"[:space:]]/ nextgroup=@' . s:field
endfor
unlet s:field

" Only an odd run of trailing backslashes continues a comment.
" Bound the native Tcl comment only where its continuation may run too far.
syntax region pdlCommentEnd transparent keepend start=/\%#=1^\s*#\ze.*\\$/
      \ start=/\%#=1;\s*#\ze.*\\$/
      \ skip=/\\\@<!\%(\\\\\)*\\$/ end=/$/ contains=tclComment
syntax region tclComment start=/^\s*[\x0b\x0c][[:space:]]*#/
      \ start=/;\s*[\x0b\x0c][[:space:]]*#/hs=s+1
      \ skip=/\\\@<!\%(\\\\\)*\\$/ end=/$/ contains=tclTodo,@Spell
syntax region tclComment contained start=/{[[:space:]]*#/hs=s+1 skip=/\\\@<!\%(\\\\\)*\\$/ end=/$/ contains=tclTodo,@Spell

" Recover grouped scan data when scrolling back into a continuation.
syntax sync minlines=50

highlight default link pdlCommand Statement
highlight default link pdlProcedure Function
highlight default link pdlConstant Constant
highlight default link pdlWriteMode pdlConstant
highlight default link pdlTapState pdlConstant
highlight default link pdlNumber Number
highlight default link pdlPeriodUnit pdlNumber
highlight default link pdlOption PreProc
let b:current_syntax = 'pdl'
let &cpo = s:save_cpo
unlet s:save_cpo
