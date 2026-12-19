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
" All three openers check one ASCII separator. The backtracking engine
" with an atomic boundary checks it before scanning long whitespace runs.
syntax match pdlStart transparent /\%#=1\%(^\|[;{[]\@1<=\)\@>[[:space:]]*\zei[A-Z]/
      \ nextgroup=pdlCommand containedin=tclEmbeddedStatement
" A literal command in eval [list ...] or command-position {*}[list ...].
" Plain lists and computed command names stay under the Tcl runtime.
syntax match pdlStart transparent /\%(\%(^\|[;{[]\)\s*\%({\*}\|eval\s\+\)\)\@<=\[list\ze\s\+i[A-Z]/
      \ contains=tclCommand nextgroup=pdlCommand skipwhite
" Inside a substitution Tcl owns the brackets. Only check the space after
" list in this context, avoiding a backward search at every top-level word.
syntax match pdlStart contained transparent /\%(\%(^\|[;{[]\)\s*\%({\*}\|eval\s\+\)\[list\)\@<=\s\+\zei[A-Z]/
      \ nextgroup=pdlCommand containedin=tclEmbeddedStatement
syntax keyword pdlCommand contained nextgroup=pdlArguments,pdlCommandClose
      \ iPDLLevel iProcsForModule iUseProcNameSpace iPrefix
      \ iReset iRead iWrite iScan iOverrideScanInterface iApply iClock
      \ iClockOverride iRunLoop iMerge iTake iRelease iNote iState
      \ iGetReadData iGetMiscompares iGetStatus iSetFail
" Tessent Shell commands and spellings observed in generated PDL.
syntax keyword pdlCommand contained nextgroup=pdlArguments,pdlCommandClose
      \ iForcePort iComparePort iPulseClock iSuspendPdlRetargeting
      \ iResumePdlRetargeting iEvent iGoToTapState
syntax keyword pdlCommand contained iCall nextgroup=@pdlProcName skipwhite
syntax keyword pdlCommand contained iProc iTopProc nextgroup=@pdlDefinition skipwhite
syntax cluster pdlDefinition contains=pdlDefName,pdlDefContinue
syntax match pdlDefContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlDefinition skipwhite skipnl
syntax cluster pdlProcName contains=pdlProcedure,pdlProcContinue,pdlDynamic
syntax match pdlQuoteStart contained transparent /"\s*\zei[A-Z]/ nextgroup=pdlCommand
" In {*}{{iPDLLevel} ...} the first closing brace ends only the verb.
" Bound the backward search at each } to the verb and nearby list opener.
syntax match pdlCommandClose contained transparent /\%({\*}{\s*{i[A-Z]\w*\)\@64<=}/ nextgroup=pdlArguments
" A computed or quoted procedure name is itself a Tcl argument.
syntax match pdlDynamic contained transparent /\ze[{$"[]/ nextgroup=pdlArguments
" Preserve Tcl's whitespace-sensitive quote and expansion openers.
syntax match pdlDynamic contained transparent /\ze\s\+\%({\*}\S\|"\%([^"\\]\|\\.\)*"\)/ nextgroup=pdlArguments
syntax match pdlDynamic contained transparent /{[A-Za-z][A-Za-z0-9_.:]*}/ contains=pdlProcedure nextgroup=pdlArguments
syntax match pdlProcContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlProcName skipwhite skipnl
" Reuse Tcl's continuation highlight. A continued argument is still data,
" while a continuation after a command separator still expects a verb.
syntax match pdlArgContinue transparent /\\\@<!\%(\\\\\)*\\$/ contains=tclLineContinue
      \ nextgroup=pdlContinuedWord,pdlArgContinue skipwhite skipnl
syntax match pdlStart transparent /\%#=1\%(^\|[;{[]\@1<=\)\@>\s*\\$/ contains=tclLineContinue
      \ nextgroup=pdlCommand,tclComment skipwhite skipnl containedin=tclEmbeddedStatement
syntax match pdlContinuedWord contained transparent /i[A-Z]\w*/ contains=NONE
syntax match pdlProcedure contained nextgroup=pdlArguments /\<[A-Za-z][A-Za-z0-9_.:]*\>/
" Calls accept braced values. Only declarations introduce a script body.
syntax match pdlDefName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=pdlProcedure nextgroup=@pdlArgs skipwhite
" A literal expansion may supply the name, formal list and body together.
" Hand the first actual word back to the normal declaration rules.
syntax match pdlDefName contained transparent /\s\+{\*}\ze\$/ contains=tclExpand nextgroup=@pdlDefinition
syntax match pdlDefName contained transparent /\s\+{\*}{/ contains=tclExpand nextgroup=@pdlDefinition skipwhite
" Tcl can supply the procedure name or its arguments without changing the body.
syntax match pdlDefName contained transparent /\$\S\+/ contains=tclVarRef nextgroup=@pdlArgs skipwhite
syntax cluster pdlArgs contains=pdlArgList,pdlListContinue
syntax match pdlListContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlArgs skipwhite skipnl
syntax match pdlArgList contained transparent /\$\S\+/ contains=tclVarRef nextgroup=@pdlBody skipwhite
" Keep the preceding space so Tcl recognizes the opening quote.
syntax match pdlDefName contained transparent /\s\+"\%([^"\\]\|\\.\)*"/ contains=tclString nextgroup=@pdlArgs skipwhite
syntax match pdlArgList contained transparent /\s\+"\%([^"\\]\|\\.\)*"/ contains=tclString nextgroup=@pdlBody skipwhite
syntax match pdlArgList contained transparent /\[list\>\%([^][\\]\|\\\_.\)*\]/
      \ contains=tclCommand,tclString,tclNumber,tclVarRef,tclLineContinue,pdlStart,pdlLiteralStart
      \ nextgroup=@pdlBody skipwhite
syntax match pdlArgList contained transparent /\s\+{\*}\ze\S/ contains=tclExpand nextgroup=pdlArgList,pdlArgOpen
syntax match pdlArgOpen contained transparent /{/ nextgroup=pdlArgList,pdlSingleArg skipwhite
syntax match pdlSingleArg contained transparent /[A-Za-z][A-Za-z0-9_]*/ contains=NONE nextgroup=@pdlBody skipwhite
" Require a separate body opener. Origen e22 omits the argument list and
" its first statement may itself contain braces. Allow two nested levels
" of braced data inside a {name default} pair.
let s:braced = '{\%(\_[^{}\\]\|\\\_.\)*}'
for s:depth in range(3)
  let s:braced = '{\%(\_[^{}\\]\|\\\_.\|' . s:braced . '\)*}'
endfor
execute 'syntax match pdlArgList contained transparent /' . s:braced . '\ze\%(\s\|\\\n\)*{/'
      \ . ' contains=tclNumber,tclLineContinue,tclString,tclVarRef nextgroup=@pdlBody skipwhite'
unlet s:depth
syntax cluster pdlBody contains=pdlBodyContinue,tclComment
syntax match pdlBodyContinue contained transparent /\\\ze\n\s*\S/ contains=tclLineContinue
      \ nextgroup=@pdlBody skipwhite skipnl

" Braced Tcl data can contain command spellings, nested braces and newlines.
" Suppress PDL starts while retaining the editor's native Tcl syntax groups.
" Match the verb once. lc skips the word already colored by Tcl and
" pdlLiteralWord then walks the arguments without rescanning the line.
for s:verb in ['set', 'append', 'lappend', 'return', 'puts', 'list']
  execute 'syntax match pdlLiteralStart transparent /\%#=1' . s:verb
        \ . '\%(\%(^\|[;{[]\)\s*' . s:verb . '\)\@<=\ze\s[^][;{}]*{/lc=' . strlen(s:verb)
        \ . ' containedin=tclEmbeddedStatement nextgroup=pdlLiteralWord'
endfor
unlet s:verb
" K04 and T11. An expansion in argument position supplies data. At command
" position an empty list leaves the next word in charge, and a nonempty
" literal list may be followed by additional arguments.
syntax match pdlLiteralStart transparent /\s{\*}\ze{/ contains=tclExpand nextgroup=pdlLiteral
syntax match pdlStart transparent /\%#=1\%(^\|[;{[]\@1<=\)\@>\s*{\*}\ze[{"]/
      \ contains=tclExpand nextgroup=pdlListCommand,pdlEmpty
syntax match pdlEmpty contained transparent /{}\ze\s\+i[A-Z]/ nextgroup=pdlCommand skipwhite
syntax match pdlListCommand contained transparent /{\s*i[A-Z]\w*\%([^{}\\]\|\\\_.\)*}/
      \ contains=pdlStart,tclLineContinue,tclNumber nextgroup=pdlArguments
syntax match pdlListCommand contained transparent /"\s*i[A-Z]\w*\%([^"\\]\|\\\_.\)*"/
      \ contains=pdlStart,pdlQuoteStart,tclLineContinue,tclVarRef,tclEmbeddedStatement nextgroup=pdlArguments
syntax region pdlLiteral contained transparent keepend extend start=/{/ skip=/\\./ end=/}/
      \ contains=TOP,pdlStart,pdlLiteralStart containedin=pdlLiteral
      \ nextgroup=pdlLiteralWord
" Carry list context forward without searching back to the command. Leave
" the space before a quoted word available for Tcl's string opener.
syntax match pdlLiteralWord contained transparent /\s\+\%({\*}\)\=\ze{/ contains=tclExpand nextgroup=pdlLiteral
syntax match pdlLiteralWord contained transparent /\s\+\%([^][;{}"\\[:space:]]\+\|${[^}]*}\|"\%([^"\\]\|\\.\)*"\)\ze\s/
      \ contains=TOP,pdlStart,pdlLiteralStart nextgroup=pdlLiteralWord

" Only a PDL command introduces PDL options and literals. Tcl handles quoting,
" ordinary numbers, variables and nested bracket substitutions in its arguments.
syntax region pdlArguments contained transparent start=/\s/ start=/\ze[{$"[]/ start=/\ze\\$/ end=/\ze[;}\]]\|$/
      \ contains=tclString,tclNumber,tclVarRef,tclEmbeddedStatement,tclSpecial,pdlArgContinue,pdlEscape,pdlExpansion
" Level 1: only literal lists expanded into a PDL command supply PDL options.
" Keep Tcl's {*} highlight and leave other command substitutions to Tcl.
syntax match pdlExpansion contained transparent /\s{\*}\ze\S/ contains=tclExpand nextgroup=pdlExpanded
syntax region pdlExpanded contained transparent matchgroup=Delimiter
      \ start=/{/ end=/}/ end=/\ze\n\s*i[A-Z]/
      \ contains=tclNumber,tclString,tclLineContinue,pdlValue,pdlOption,pdlConstant
syntax region pdlExpanded contained transparent matchgroup=Delimiter
      \ start=/\[\zelist\>/ end=/\]/ end=/\ze\n\s*i[A-Z]/
      \ contains=tclCommand,tclNumber,tclString,tclVarRef,tclEmbeddedStatement,tclLineContinue,pdlValue,pdlOption,pdlConstant
" Consume escaped backslashes in pairs before Tcl tests for an escaped bracket.
syntax match pdlEscape contained transparent /\\[\\;]/ contains=NONE
" Use the same balanced words as procedure defaults. Quotes and semicolons
" inside a braced note must not terminate the surrounding command.
execute 'syntax match pdlValue contained transparent keepend /' . s:braced . '/ containedin=pdlArguments'
      \ . ' contains=tclNumber,tclVarRef,tclString'
unlet s:braced
" Match from the separator before the first list item, so Tcl commands
" such as read can also be used as procedure names. Leave later items alone.
let s:list = '{\*}\%({\|\[list\>\)'
let s:call = '\%(^\|[;{[]\)\s*iCall\%(\s\|\\\n\)\+' . s:list
let s:proc = '[A-Za-z][A-Za-z0-9_.:]*'
execute 'syntax match pdlCallTarget contained transparent /\%(' . s:list . '\)\@8<='
      \ . '\%(' . s:call . '\)\@<=\s*\%({'
      \ . s:proc . '}\|' . s:proc . '\>\)/ containedin=pdlExpanded contains=pdlProcedure'
unlet s:list s:call s:proc
" IEEE 7.5.3 allows numbers and argument references on either side of a
" vector range. Leave scripts with command words or spaces to Tcl.
let s:number = '[0-9][0-9a-fA-FxX]*'
let s:index = '\%(' . s:number . '\|\$[A-Za-z][A-Za-z0-9_]*\)'
" A lone [$cmd] is a Tcl substitution unless attached to a name.
execute 'syntax match pdlIndex contained transparent /\[\%(' . s:number
      \ . '\|\%(\k\[\)\@2<=\$\w\+\|' . s:index . ':' . s:index . '\)\]/'
      \ . ' containedin=pdlArguments,pdlExpanded contains=tclNumber,tclVarRef'
unlet s:index s:number
" A braced single switch is still an option. Longer note text remains data.
syntax match pdlOptionWord contained transparent /{-\w\+}/ containedin=pdlArguments,pdlExpanded contains=pdlOption
syntax keyword pdlConstant STD_1687_2014 contained containedin=pdlArguments
syntax match pdlNumber contained /\<0[xX]\x*[xX][0-9a-fA-FxX]*\>/ containedin=pdlArguments,pdlArgList,pdlValue,pdlExpanded,pdlIndex
syntax match pdlNumber contained /\<0[bB][01xX]\+\>/ containedin=pdlArguments,pdlArgList,pdlValue,pdlExpanded,pdlIndex
" IEEE fractional times and integer times found in vendor patterns.
syntax match pdlNumber contained /\<\d\+\%(\.\d\+\%(e-\d\+\)\=\)\=[afpnum]\=s\>/ containedin=pdlArguments,pdlExpanded
let s:options = 'version iProcNameSpace sync ir chain stable capture update broadcast'
      \ . ' together source freqMultiplier freqDivider tck sck time begin end comment'
      \ . ' status bin hex dec clear quit LastWrittenValue LastReadValue LastMiscompareValue'
let s:tessent = 'end_in_pause persistent ignore_when_value_already_present skip_model_state_simulation'
      \ . ' period error_on_conflict after release not_persistent'
execute 'syntax match pdlOption contained /[^{[:space:]]\@<!-\%(' . join(split(s:options . ' ' . s:tessent), '\|')
      \ . '\)\>/ containedin=pdlArguments'
unlet s:options s:tessent

" Only -si and -so introduce grouped scan data. Leave dynamic values to Tcl.
syntax cluster pdlScanData contains=pdlNumber,tclString,pdlScanContinue
syntax match pdlOptionWord contained transparent /{-s[io]}/ containedin=pdlArguments,pdlExpanded
      \ contains=pdlOption nextgroup=@pdlScanData skipwhite
syntax match pdlOption contained /[^{[:space:]]\@<!-s[io]\>/ containedin=pdlArguments nextgroup=@pdlScanData skipwhite
syntax match pdlScanContinue contained transparent /\\$/ contains=tclLineContinue nextgroup=@pdlScanData skipwhite skipnl
let s:space = '\%(\_s\|\\\n\)*'
let s:scan = s:space . '0\%([bB]\%(' . s:space . '[01xX]\)\+'
      \ . '\|[xX]\%(' . s:space . '[0-9a-fA-FxX]\)\+\)' . s:space
execute 'syntax match pdlNumber contained /{' . s:scan . '}/'
" An unfinished quoted vector should not turn the next PDL command into text.
execute 'syntax match pdlNumber contained /"' . s:scan . '\ze\n\s*i[A-Z]/'
execute 'syntax match pdlNumber contained /"' . s:scan . '"/'
unlet s:space s:scan
" Only an odd run of trailing backslashes continues a comment.
" Bound the native Tcl comment only where its continuation may run too far.
syntax region pdlCommentEnd transparent keepend start=/\%(^\|;\)\s*#\ze.*\\$/
      \ skip=/\\\@<!\%(\\\\\)*\\$/ end=/$/ contains=tclComment
syntax region tclComment contained start=/{\s*#/hs=s+1 skip=/\\\@<!\%(\\\\\)*\\$/ end=/$/ contains=tclTodo,@Spell

" Recover grouped scan data when scrolling back into a continuation.
syntax sync minlines=50

highlight default link pdlCommand Statement
highlight default link pdlProcedure Function
highlight default link pdlConstant Constant
highlight default link pdlNumber Number
highlight default link pdlOption PreProc
let b:current_syntax = 'pdl'
let &cpo = s:save_cpo
unlet s:save_cpo
