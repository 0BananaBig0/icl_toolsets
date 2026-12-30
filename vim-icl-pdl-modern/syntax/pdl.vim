" Copyright 2026 The ICL Toolsets Authors. SPDX-License-Identifier: MIT
" IEEE 1687-2014 clauses 7-8: extend the editor's Tcl runtime, never ICL syntax.
if exists('b:current_syntax')
  finish
endif
runtime! syntax/tcl.vim
if !exists('b:current_syntax')
  echohl WarningMsg
  echomsg 'vim-icl-pdl-modern could not load syntax/tcl.vim. PDL highlighting is incomplete. Check runtimepath.'
  echohl None
endif
unlet! b:current_syntax
let s:save_cpo = &cpo
set cpo&vim
syntax case match
syntax iskeyword @,48-57,_,192-255

" Tk regions can hide subsequent commands in 'global message; iApply'.
" Clear only the regions in this buffer. Tcl command keywords remain active.
for s:region in ['tcltkWidget', 'tcltkCommand', 'tcltkPackConf']
  if hlexists(s:region)
    execute 'syntax clear ' . s:region
  endif
endfor
unlet s:region

" IEEE 7.7 permits CRLF. A Unix buffer can retain the CR in mixed files.
syntax match tclLineContinue /\\\r$/
let s:ws = '\%([[:space:]]\|\\\r\=\n\)'
let s:gap = s:ws . '\+'
" Bracketed script boundaries and grouped vectors also allow plain newlines.
let s:lineBreak = '\\\=\r\=\n'
let s:listSpace = '\%([[:space:]]\|' . s:lineBreak . '\)'
let s:space = s:listSpace . '*'
" A command substitution can end before a suffix, as in [iGetReadData r -hex]x.
let s:wordEnd = '\ze}*\%([];[:space:]]\|\\\=\r\=$\)'
" Outside a substitution, ] belongs to the word. A closing script brace
" can still precede the end of an enclosing substitution, as in {iApply}].
let s:bareEnd = '\ze}*\%([;[:space:]]\|\\\=\r\=$\|}]\)'
" Protect a lone continuation even when a pending argument consumes it.
" For longer runs pdlMessageEscape consumes pairs and tclLineContinue
" extends the region over any remaining backslash. Bound the lookbehind.
let s:lineEnd = '\|\%($\)\%(\\\@1<!\\\r\=\)\@3<!/'
let s:innerStop = '\ze[]};]' . s:lineEnd
let s:outerStop = '\ze[};]' . s:lineEnd
let s:commandEnd = ' end=/\%#=1' . s:innerStop
let s:outerEnd = ' end=/\%#=1' . s:outerStop
" Tcl's string pattern needs the character before the quote. A continuation,
" expansion or pending argument can already have consumed that character.
syntax region tclString start=/^"/ start=/"\%({\*}"\|[{\x0b\x0c\r]"\)\@4<=/ skip=/\\\\\|\\"/ end=/"/
      \ contains=@tclSpecialC,@tclVarRefC,tclEmbeddedStatement,@Spell
" Keep option-like list elements such as -si out of the PDL switch rules.
syntax cluster pdlListArgs contains=pdlListItem,pdlListContinue
syntax cluster pdlOuterListArgs contains=pdlOuterListItem,pdlOuterListContinue
" Keep a failed set continuation linear on long lines with no backslash.
syntax match pdlLiteralContinue contained transparent /\%#=2\%([[:space:]]*\\\r\=\n\)\+\ze[[:space:]]*{/
      \ contains=tclLineContinue nextgroup=pdlMessage
syntax keyword tclCommand set nextgroup=pdlSetVariable
" Tcl permits runs of two or more colons and an empty array name.
" Keep a single colon available for the range in r[$hi:$lo].
let s:varName = '\%(\%(\w\|::\+\)\+\|(\@=\)'
" A bare set target must stay within one word, unlike a $name(index) reference.
execute 'syntax match pdlSetVariable contained transparent /\%#=2' . s:gap
      \ . s:varName . '\%(([$:A-Za-z0-9_{},.\/-]*)\)\=/'
      \ . ' contains=tclVarRef,tclLineContinue nextgroup=pdlMessage,pdlLiteralContinue,pdlVectorGap,pdlSetData'
" Static assignment values such as iWrite and -sync are ordinary Tcl data.
execute 'syntax match pdlSetData contained transparent /\%#=2' . s:gap . '-\=\h[A-Za-z0-9_.:]*'
      \ . s:wordEnd . '/ contains=tclBoolean,tclLineContinue'
" Tcl set, PDL cycle counts and clock factors can supply computed digits.
execute 'syntax match pdlVectorGap contained transparent /\%#=2' . s:gap
      \ . '\ze0[bBxX][$[]/ contains=tclLineContinue nextgroup=pdlNumber'

" Check Tcl word boundaries once. me=s leaves the word for keyword lookup
" and the command's own nextgroup, including inside a bracketed script.
" A global :: prefix is allowed only at the beginning of a word.
let s:initial = '\<i\%(\%(^\|[[{;[:space:]]\)\%(::\)\=i\)\@4<='
let s:head = 'syntax match pdlCommandStart transparent /\%#=1' . s:initial . '\u\a*'
let s:dispatch = '/me=s nextgroup=pdlCommand,'
execute s:head . s:bareEnd . s:dispatch
      \ . 'pdlOuterClockArgs,pdlOuterScanArgs,pdlOuterWriteArgs,pdlOuterPortArgs'
" Tcl's runtime only opens tclEmbeddedStatement in a contained context.
" Keep bare substitutions active across semicolons and newlines too.
syntax region pdlBareScript transparent start=/\[/ end=/\]/ contains=TOP
" Leave ordinary calls on the keyword path. Only a braced script ends
" iCall at }, and only a command substitution ends it at ].
let s:bodies = 'pdlSubstBrace,pdlScriptBrace,pdlCommentBody,pdlCaseArm,pdlCatchBody,pdlOuterCatchBody,pdlCallScript'
" Punctuation in a bare Tcl word can follow a PDL name. Spell slash as
" a character code so the class never includes a literal backslash.
let s:callPunct = '+=,\x2f%&|*!?@~^<>-'
let s:callSpecial = '\\[{"$' . s:callPunct
let s:callSuffix = {'pdlOuter': ']}', 'pdlBraced': ']', 'pdl': '}'}
for [s:p, s:where, s:close] in [['pdlOuter', '', ''],
      \ ['pdlBraced', ' contained containedin=' . s:bodies, '}'],
      \ ['pdl', ' contained containedin=tclEmbeddedStatement,pdlBareScript', ']']]
  if s:p ==# 'pdl'
    " Stop both command searches at the bracket of this substitution.
    " me=s leaves it to Tcl. No command keyword can start at ].
    execute s:head . s:wordEnd . '\|]' . s:dispatch . 'pdlClockArgs,pdlScanArgs,pdlWriteArgs,pdlPortArgs' . s:where
  endif
  execute 'syntax match pdlCommandStart transparent /\%#=1' . s:initial . 'Call\>'
        \ . '\%([^]};' . s:callSpecial . ']*[' . (s:p ==# 'pdl' ? '}' : ']}') . s:callSpecial . ']\)\@='
        \ . s:bareEnd . (s:p ==# 'pdl' ? '\|]' : '') . '/me=s nextgroup=' . s:p . 'CallArgs' . s:where
  execute 'syntax region ' . s:p . 'CallArgs contained transparent start=/iCall\>/'
        \ . ' end=/\%#=1\ze[' . s:close . ';]' . s:lineEnd . ' contains=TOP'
endfor
unlet s:p s:where s:close s:head s:dispatch s:lineEnd s:callSpecial
syntax keyword pdlCommand iReset iApply iMerge iGetStatus contained nextgroup=pdlExpansion
" Check the gap once for IEEE counts, Synopsys -tck first and computed
" durations. Leave the whitespace before a quoted argument to Tcl.
let s:timeStart = '[0-9.eE+-]*\%(\$\%(\w\|[({]\|::\)\|\[\)'
syntax keyword pdlCommand iRunLoop contained nextgroup=pdlExpansion,pdlOuterRunPrefix
" Bracketed scripts use the same keywords, but the final argument can
" end at ]. The transparent match keeps each command's public group.
for [s:cmd, s:args] in [['RunLoop', 'pdlExpansion,pdlRunPrefix'],
      \ ['Note', '@pdlNote'], ['SetFail', '@pdlText'],
      \ ['\%(Prefix\|UseProcNameSpace\)', '@pdlPrefixArg skipwhite'],
      \ ['PDLLevel', '@pdlLevelArg skipwhite'], ['GoToTapState', '@pdlTapState skipwhite']]
  execute 'syntax match pdlInnerCommand contained transparent excludenl containedin=tclEmbeddedStatement,pdlBareScript'
        \ . ' /\%#=1' . s:initial . s:cmd . s:wordEnd . '/ contains=pdlCommand nextgroup=' . s:args
endfor
for [s:cmd, s:args] in [['Note', '@pdlBracedNote'], ['SetFail', '@pdlBracedText']]
  execute 'syntax match pdlInnerCommand contained transparent excludenl containedin=' . s:bodies
        \ . ' /\%#=1' . s:initial . s:cmd . s:bareEnd . '/ contains=pdlCommand nextgroup=' . s:args
endfor
unlet s:initial s:cmd s:args
for s:p in ['pdl', 'pdlOuter']
  execute 'syntax match ' . s:p . 'RunPrefix contained transparent /\%#=2' . s:gap
        \ . '\%(\%(-tck' . s:gap . '\)\=\ze0[bBxX][$[]\|-time' . s:gap . '\ze' . s:timeStart . '\)'
        \ . '/ contains=tclLineContinue,pdlOption nextgroup=pdlNumber,' . s:p . 'DurationWord'
endfor
unlet s:p
" TestMAX PDL-1008 shows -level here. Tcl return also takes -level.
syntax keyword pdlCommand iPDLLevel contained nextgroup=@pdlOuterLevelArg skipwhite
syntax cluster pdlLevelArg contains=pdlLevelOption,pdlLevelContinue,pdlGrouped,pdlValue
syntax cluster pdlOuterLevelArg contains=pdlOuterLevelOption,pdlOuterLevelContinue,pdlGrouped,pdlValue
syntax cluster pdlLevelValue contains=pdlGrouped,pdlValue,pdlNameContinue
execute 'syntax match pdlOuterLevelOption contained transparent excludenl /-level' . s:bareEnd
      \ . '/ contains=pdlLevelOption nextgroup=@pdlLevelValue skipwhite'
" Tcl braces make the message literal. Quoted messages still use Tcl syntax.
syntax keyword pdlCommand iNote contained nextgroup=@pdlOuterNote
syntax keyword pdlCommand iSetFail contained nextgroup=@pdlOuterText
" Only the first iNote word can be a tag. Leave the space for Tcl quotes.
" A continuation can place the next word in column one.
let s:tag = '\%(comment\|status\)'
" Vim searches for the end again after each contained item. Stop the
" search on its first character so long words with many items stay linear.
" The contained item takes precedence there and extends the region.
let s:child = '\%#=1[{[]\|\\\ze[^\r]\|\$\ze\%(\w\|::\w\)\|'
let s:wordStops = {}
let s:callEnd = {}
" Only an enclosing substitution or script can claim a closing delimiter.
for [s:p, s:close, s:end] in [['pdl', ']', s:wordEnd], ['pdlOuter', '', s:bareEnd], ['pdlBraced', '}', s:bareEnd]]
  for s:kind in ['Note', 'Text']
    let s:target = s:p . s:kind
    let s:guard = s:kind ==# 'Note' ? '\%(-' . s:tag . '[]{}]\)\@!' : ''
    execute 'syntax cluster ' . s:target . ' contains=pdlExpansion,pdlMessage,' . s:target . 'Continue,' . s:target . 'Gap'
    " Include the first character so the enclosing gap selects the word end.
    execute 'syntax match ' . s:target . 'Gap contained transparent /[[:space:]]*' . s:guard
          \ . '[^' . s:close . ';{"[:space:]]/ contains=NONE'
    execute 'syntax match ' . s:target . 'Continue contained transparent /[[:space:]]*\\\r\=$/'
          \ . ' contains=tclLineContinue nextgroup=@' . s:target . ' skipnl'
  endfor
  execute 'syntax cluster ' . s:p . 'Note add=' . s:p . 'MessageTag'
  execute 'syntax match ' . s:p . 'MessageTag contained transparent /\%#=1[[:space:]]*-' . s:tag . s:end
        \ . '/ contains=pdlOption nextgroup=@' . s:p . 'Text'
  " A tag prefix followed by a literal brace is not an option.
  if s:close !=# '}'
    execute 'syntax match ' . s:p . 'MessageTag contained transparent /\%#=1[[:space:]]*-' . s:tag
          \ . '\ze}/ contains=NONE'
  endif
  " A brace inside a bare word is literal. Do not group spaces or commands
  " inside it, and leave the closing bracket of a substitution to Tcl.
  let s:separator = '\ze\%([' . s:close . ';[:space:]]\|\\\=\r\=$\)'
  let s:callEnd[s:p] = s:separator
  let s:items = ' contains=' . s:p . 'WordBrace,tclVarRef,tclEmbeddedStatement,pdlMessageEscape'
  execute 'syntax region ' . s:p . 'WordBrace contained transparent start=/{/ excludenl end=/'
        \ . s:child . '}\|' . s:separator . '/' . s:items
  let s:wordStops[s:p] = ' end=/' . s:child . s:separator . '/' . s:items
  execute 'syntax region pdlBareMessage contained containedin=' . s:p . 'NoteGap,' . s:p . 'TextGap start=/\S/'
        \ . s:wordStops[s:p]
endfor
unlet s:target s:guard s:kind s:p s:close s:end s:separator s:items s:child
" Level 1 uses Tcl names, including $_name and $1. Some rules, such as
" vector bounds, need to see the end of a variable before choosing a group.
let s:cmdChar = '\%([^][\\]\|\\.\)'
let s:subcmd = '\[\%(' . s:cmdChar . '\|\[' . s:cmdChar . '*\]\)*\]'
" Keep the common preview small. Deeper indices use the same recursive
" key region as ordinary operands once the array opener is known.
let s:keyEscape = '\\\%(\r\=\n\|.\)\|\${[^}]*}'
let s:keyAtom = '[^()\\[$]\|' . s:keyEscape . '\|\${\@!'
let s:keyPart = s:keyAtom . '\|' . s:subcmd
let s:arrayKey = '(\%(' . s:keyPart . '\|(\%(' . s:keyPart . '\)*)\)*)'
let s:variable = '\$\%({[^}]*}\|' . s:varName . '\%(' . s:arrayKey . '\)\=\)'
let s:deepKey = '\%(0[bBxX]\)\=\$' . s:varName . '\%(' . s:arrayKey . '\)\@!('
" A complete match must protect ] and ) in braced and quoted arguments.
" The recursive fallback only previews a possible continuation. It lets
" Tcl handle ambiguous quoting, comments and deeper substitutions.
function! s:KeyItems(atom, opener, commandChar) abort
  let cmd = '\[\%(' . a:commandChar . '\)*\]'
  for depth in range(2)
    let cmd = '\[\%(' . a:commandChar . '\|' . cmd . '\)*\]'
  endfor
  let part = a:atom . '\|' . cmd
  let items = part
  for depth in range(3)
    let items = part . '\|' . a:opener . '\%(\n\|' . items . '\)*)'
  endfor
  return items
endfunction
let s:item = '\_[^{}\\]\|\\\_.'
let s:braces = '{\%(' . s:item . '\)*}'
let s:flat = '{\%(' . s:item . '\|' . s:braces . '\)*}'
let s:quoted = '"\%(\_[^"\\[]\|\\\_.\)*"'
let s:grouped = '\%(\_s\|[[;]\)\@1<=\%(' . s:flat . '\|' . s:quoted . '\)'
" In Tcl 8.6 a bare ( is index data. Reserve $name( for child lookups
" so a missing outer close cannot be satisfied by a child's close.
let s:child = s:varName . '('
let s:literal = '[^)\\[$]\|' . s:keyEscape . '\|\$\%({\|' . s:child . '\)\@!'
let s:items = s:KeyItems(s:literal, '\$' . s:child, '\_[^][\\{"#]\|\\\_.\|' . s:grouped)
let s:completeKey = '(\%(\n\|' . s:items . '\)*)'
unlet s:literal s:child s:keyEscape
" Only the fallback can revisit the tail at each newline. Limit that
" search and check for a nearby close before trying to balance it.
let s:nearClose = '\%(\%(\n[^)]*\)\{1,32})\)\@='
let s:items = s:KeyItems(s:keyAtom, '(', '\_[^][\\]\|\\\_.\|' . s:braces)
let s:keyTail = s:nearClose . '\%(\n\%(' . s:items . '\)*\)\{1,32})'
delfunction s:KeyItems
unlet s:cmdChar s:keyAtom s:keyPart s:arrayKey s:nearClose s:item s:braces s:quoted s:grouped s:items
" A contained command extends the key past its opener. Stop searching
" there if another bracket follows before the close. Leave an unfinished
" [ without a partner to the ordinary recovery at the parenthesis.
execute 'syntax match tclVarRef /\%#=2\$' . s:varName . '/ nextgroup=pdlArrayKey,pdlCompleteKey'
let s:keyContents = ' contains=tclVarRef,tclNumber,pdlNumber,pdlKeySub,pdlMessageEscape,tclLineContinue'
execute 'syntax region pdlArrayKey contained transparent start=/(/ excludenl end=/\%#=2)\|\[\ze[^][)]*[][]\|\%($\)\%(' . s:keyTail . '\)\@!/'
      \ . s:keyContents . ',pdlArrayKey'
" Match a complete key once instead of previewing each line.
execute 'syntax match pdlCompleteKey contained transparent /\%#=2' . s:completeKey . '/' . s:keyContents
unlet s:keyTail s:completeKey s:keyContents
let s:argumentEnd = '\ze\%([]};[:space:]]\|\\\=\r\=$\)'
syntax region pdlMessage contained matchgroup=pdlMessage start=/\%#=2[[:space:]]*{/ end=/}/
      \ contains=pdlMessage,pdlMessageEscape
" Treat expansions as list data only in argument positions. An expansion
" at the start of a script can supply the command itself.
syntax match pdlExpansion contained transparent /[[:space:]]*{\*}\ze{/ contains=tclExpand nextgroup=pdlMessage
" Keep Tcl switches in generated Tessent scripts out of the PDL option list.
syntax keyword tclConditional switch containedin=tclEmbeddedStatement nextgroup=pdlCaseArgs,pdlCaseHeader
syntax match tcltkSwitch contained /-\%(code\|nocase\|strict\|length\|failindex\|start\)/
execute 'syntax match pdlCaseArgs contained transparent /\%#=2' . s:gap . '-nocase'
      \ . s:wordEnd . '/ contains=tclLineContinue,tcltkSwitch'
" Match pairs together to avoid rescanning the enclosing region for each
" escape. Keep a quote after escaped whitespace in the same bare word.
syntax match pdlMessageEscape contained transparent /\%#=2\%(\\\\\)\+\|\\\%([[:space:]]"\|[^\r]\)/ contains=NONE
      \ containedin=pdlCatchBody,pdlOuterCatchBody,pdlCommentBody,pdlScriptBrace,pdlSubstBrace
" IEEE 7.6(k): a command spelling in a static target or enum position is a name.
" Tessent IJTAG 2023.4 uses iProcTargetModule in its PDL Namespaces examples.
syntax keyword pdlCommand iProcsForModule iProcTargetModule iRead
      \ iOverrideScanInterface iClock iTake iRelease iState
      \ iGetReadData iGetMiscompares contained
      \ nextgroup=@pdlOperand skipwhite
" IEEE 7.9.6–7.9.7 reserve a lone dash for resetting the first argument.
syntax keyword pdlCommand iUseProcNameSpace iPrefix contained
      \ nextgroup=@pdlOuterPrefixArg skipwhite
syntax cluster pdlPrefixArg contains=@pdlOperand,pdlPrefixReset,pdlPrefixContinue
syntax cluster pdlOuterPrefixArg contains=@pdlOperand,pdlOuterPrefixReset,pdlOuterPrefixContinue
execute 'syntax match pdlOuterPrefixReset contained transparent excludenl /-' . s:bareEnd . '/ contains=pdlPrefixReset'
" Check the command boundary only after matching a known helper. Its
" opening bracket may already belong to a Tcl substitution.
syntax cluster pdlScopeArg contains=pdlOption,pdlScopeContinue
syntax cluster pdlOuterScopeArg contains=pdlOuterScopeOption,pdlOuterScopeContinue
execute 'syntax match pdlOuterScopeOption contained transparent excludenl /-\a\w*' . s:bareEnd . '/ contains=pdlOption'
let s:queries = 'display_message add_config_message getenv get_config_elements get_config_value'
      \ . ' get_current_design get_icl_instances get_icl_modules get_iclock_option'
      \ . ' get_logic_bist_pattern_data get_name_list get_pattern_set_option get_single_attribute_value'
      \ . ' get_single_name sizeof_collection get_instrument_parent_icl_module_list'
let s:queries = '\%(' . join(split(s:queries), '\|') . '\)'
let s:commandHead = '[[:space:]]*\%(::\)\=\w\+\)\@<='
let s:commandStart = '\%(\%(^\|[[;{]\)' . s:commandHead
let s:outerStart = '\%(\%(^\|[;{]\)' . s:commandHead
unlet s:commandHead
" Keep the bracket context through catch_output's first script and the
" options that follow it. A bare ] cannot end a Shell query or its option.
for [s:p, s:end, s:where] in [['pdlOuter', s:bareEnd, ''],
      \ ['pdl', s:wordEnd, ' contained containedin=tclEmbeddedStatement,pdlBareScript']]
  for [s:pattern, s:args] in [[s:queries, s:p . 'ShellArgs'], ['get_icl_scope', '@' . s:p . 'ScopeArg skipwhite'],
        \ ['catch_output', s:p . 'CatchScript'], ['foreach_in_collection', 'pdlTwoArgs']]
    execute 'syntax match tclCommand excludenl /\%#=1\<' . s:pattern . s:commandStart . s:end
          \ . '/' . s:where . ' nextgroup=' . s:args
  endfor
  let s:catch = 'syntax match ' . s:p . 'CatchScript contained transparent /\%#=2' . s:gap
  execute s:catch . '\ze{/ contains=tclLineContinue nextgroup=' . s:p . 'CatchBody'
  execute 'syntax region ' . s:p . 'CatchBody contained transparent matchgroup=pdlFormalBrace'
        \ . ' start=/{/ end=/}/ contains=TOP nextgroup=' . s:p . 'ShellArgs'
  execute s:catch . '\%(::\)\=\h\w*\%(::\h\w*\)*/ contains=TOP nextgroup=' . s:p . 'ShellArgs'
  execute s:catch . '\%(' . s:variable . '\|["[]\)/'
        \ . ' contains=tclVarRef,tclString,tclEmbeddedStatement,tclLineContinue nextgroup=' . s:p . 'ShellArgs'
endfor
unlet s:queries s:pattern s:args s:p s:end s:where s:catch
syntax region pdlScriptBrace contained transparent containedin=pdlCatchBody,pdlOuterCatchBody,pdlCommentBody,pdlCaseArm,pdlScriptBrace
      \ matchgroup=pdlFormalBrace start=/{/ end=/}/ contains=TOP
" Track braced Tcl words even outside substitutions, so message and call
" arguments can distinguish literal closing braces from script boundaries.
syntax match pdlSubstStart transparent containedin=tclEmbeddedStatement
      \ /{\%([^[:space:]]{\)\@2<!/me=s nextgroup=pdlSubstBrace
syntax region pdlSubstBrace contained transparent containedin=pdlSubstBrace start=/{/ end=/}/ contains=TOP
" Only substitutions run commands inside these arguments. A literal ;# or ]
" must not hide the end of the command or close a surrounding substitution.
" A brace followed by more word characters cannot close a braced script.
let s:dataSkip = ' skip=/}\ze[^]};[:space:]\\]/'
for [s:group, s:extra, s:end] in [['pdlShellArgs', 'pdlShellOption', s:commandEnd],
      \ ['pdlOuterShellArgs', 'pdlOuterShellOption', s:outerEnd],
      \ ['pdlTextArgs', 'pdlDictNumber', s:commandEnd], ['pdlOuterTextArgs', 'pdlDictNumber', s:outerEnd]]
  execute 'syntax region ' . s:group . ' contained transparent start=/[[:space:]]\|\\\r\=$/' . s:dataSkip . s:end
        \ . ' contains=pdlShellLiteral,pdlQuotedWord,pdlMessageEscape,tclNumber,tclBoolean,'
        \ . 'tclVarRef,tclLineContinue,tclEmbeddedStatement,' . s:extra
endfor
unlet s:extra
" Match the separator too, so pdlMessageEscape can consume an escaped space.
syntax match pdlShellLiteral contained transparent /[[:space:]]{\|^{/ contains=pdlMessage
syntax match pdlShellLiteral contained transparent /\%([[:space:]]\|^\){\*}\ze[{"]/
      \ contains=tclExpand nextgroup=pdlMessage,tclString
syntax match pdlQuotedWord contained transparent /[[:space:]]"\|^"/ contains=tclString
" Braced Tcl patterns are literal, including command names, brackets and ;#.
" Keep substitutions in the other words and stop at the surrounding command.
for [s:group, s:end] in [['pdlDataArgs', s:commandEnd], ['pdlOuterDataArgs', s:outerEnd]]
  execute 'syntax region ' . s:group . ' contained transparent start=/[[:space:]]\|\\\r\=$/' . s:dataSkip . s:end
        \ . ' contains=pdlDataLiteral,pdlQuotedWord,pdlMessageEscape,tclNumber,tclBoolean,tclVarRef,tclLineContinue,tclEmbeddedStatement'
endfor
unlet s:group s:end
syntax match pdlDataLiteral contained transparent /[[:space:]]{\|^{/ contains=pdlDataBraces
syntax match pdlDataLiteral contained transparent /\%([[:space:]]\|^\){\*}\ze[{"]/
      \ contains=tclExpand nextgroup=pdlDataBraces,tclString
syntax region pdlDataBraces contained transparent start=/{/ end=/}/ contains=pdlDataBraces,pdlMessageEscape
" Only start data arguments in command position. A procedure named regexp
" can have a script body that still needs PDL highlighting.
for [s:word, s:group] in [['tclCommand append lappend incr puts lsort', 'TextStart'],
      \ ['tclCommand list', 'ListStart'],
      \ ['tclCommand concat join format scan split info llength lindex lrange lsearch linsert lreplace lrepeat lreverse lset', 'DataStart'],
      \ ['tclCommand regexp regsub', 'RegexStart'], ['tclCommand string', 'StringStart'],
      \ ['tclCommand dict', 'DictStart'],
      \ ['tclCommand array binary', 'OperationStart'], ['tclProcCommand return', 'ReturnStart']]
  " A semicolon or newline inside a substitution still belongs to that script.
  execute 'syntax keyword ' . s:word . ' nextgroup=pdlOuter' . s:group
  execute 'syntax keyword ' . s:word . ' contained containedin=tclEmbeddedStatement,pdlBareScript nextgroup=pdl' . s:group
endfor
let s:class = 'alnum alpha ascii boolean control digit double entier false graph integer list'
      \ . ' lower print punct space true upper wideinteger wordchar xdigit'
let s:class = '\%(' . join(split(s:class), '\|') . '\)'
" Skip a single option value before looking for the next flag. Keep Tcl
" substitutions in computed lengths and variable names visible.
let s:flagValue = s:gap . '\%(' . s:variable . '\|' . s:subcmd . '\|[[:alnum:]_.:+-]\+\|{[^{}]*}\|"[^"]*"\)'
let s:flagGroups = '/ contains=tclLineContinue,tcltkSwitch,tclVarRef,tclNumber,tclEmbeddedStatement,pdlQuotedWord,pdlDataLiteral nextgroup='
for [s:prefix, s:start, s:end, s:stop] in [['pdl', s:commandStart, s:commandEnd, s:wordEnd],
      \ ['pdlOuter', s:outerStart, s:outerEnd, s:bareEnd]]
  let s:data = s:prefix . 'DataArgs'
  let s:args = s:prefix . 'TextArgs'
  for [s:group, s:next] in [['TextStart', s:args], ['OperationStart', s:prefix . 'Operation,' . s:args],
        \ ['ReturnStart', s:prefix . 'ReturnArgs,' . s:args], ['DataStart', s:data],
        \ ['ListStart', '@' . s:prefix . 'ListArgs skipwhite'],
        \ ['DictStart', s:prefix . 'DictOp,pdlDictScript'],
        \ ['RegexStart', s:prefix . 'RegexFlag,' . s:data],
        \ ['StringStart', s:prefix . 'StringFlags,' . s:data]]
    execute 'syntax match ' . s:prefix . s:group . ' contained transparent /\%#=1' . s:start
          \ . '/ nextgroup=' . s:next
  endfor
  " Keep switches scoped to the operation. Other words are literal data.
  execute 'syntax match ' . s:prefix . 'RegexFlag contained transparent /\%#=2' . s:gap
        \ . '-\%(nocase\|all\|expanded\|indices\|inline\|line\|lineanchor\|linestop\|start' . s:flagValue . '\)' . s:stop
        \ . s:flagGroups . s:prefix . 'RegexFlag,' . s:data
  for s:pattern in ['\%(map\|match\)' . s:gap . '-nocase',
        \ '\%(compare\|equal\)\%(' . s:gap . '-\%(nocase\|length' . s:flagValue . '\)\)\+',
        \ 'is' . s:gap . s:class . '\%(' . s:gap . '-\%(strict\|failindex' . s:flagValue . '\)\)\+']
    execute 'syntax match ' . s:prefix . 'StringFlags contained transparent /\%#=2' . s:gap . s:pattern
          \ . s:stop . s:flagGroups . s:data
  endfor
  " Dictionary data can hold scan vectors. Script operations use pdlDictScript.
  execute 'syntax match ' . s:prefix . 'DictOp contained transparent /\%#=2' . s:gap
        \ . '\%(get\|set\|create\|exists\|keys\|values\|unset\|append\|incr\|lappend'
        \ . '\|remove\|replace\|merge\|size\|info\)' . s:stop
        \ . '/ contains=tclLineContinue,tclCommand nextgroup=' . s:prefix . 'DictArgs'
  execute 'syntax region ' . s:prefix . 'DictArgs contained transparent start=/[[:space:]]\|\\\r\=$/' . s:dataSkip . s:end
        \ . ' contains=pdlDictLiteral,pdlMessageEscape,pdlDictNumber,tclNumber,tclBoolean,'
        \ . 'pdlQuotedWord,tclVarRef,tclLineContinue,tclEmbeddedStatement'
  " Retain special highlighting for bare subcommands and return -code.
  " Computed subcommands go straight to the ordinary word rules.
  execute 'syntax match ' . s:prefix . 'Operation contained transparent /\%#=2' . s:gap . '\w\+' . s:stop
        \ . '/ contains=tclLineContinue,tclCommand nextgroup=' . s:args
  execute 'syntax match ' . s:prefix . 'ReturnArgs contained transparent /\%#=2' . s:gap . '-code' . s:stop
        \ . '/ contains=tclLineContinue,tcltkSwitch nextgroup=' . s:args
endfor
unlet s:word s:group s:args s:prefix s:start s:next s:pattern s:data s:end s:stop s:class
unlet s:flagValue s:flagGroups s:dataSkip
" Generated conditions compare a variable or query result with a literal list.
for s:op in ['in', 'ni']
  execute 'syntax match pdlMembership transparent containedin=tclEmbeddedStatement /\%#=2' . s:op . '\>'
        \ . '\%([{(&|!][[:space:]]*\%(' . s:variable . '\|' . s:subcmd . '\)[[:space:]]\+' . s:op . '\)\@<='
        \ . s:gap . '\ze{/ contains=tclLineContinue nextgroup=pdlMembers'
endfor
unlet s:op
syntax region pdlMembers contained transparent start=/{/ end=/}/
      \ contains=pdlMembers,pdlMessageEscape,tclNumber,tclBoolean,pdlDictDigits
" A grouped decimal word is scan data only after iScan -si or -so.
syntax match pdlDictNumber contained transparent /\<0[bBxX]/ contains=pdlNumber
syntax match pdlDictLiteral contained transparent /[[:space:]]{\|^{/ contains=pdlDictBraces
syntax match pdlDictLiteral contained transparent /\%([[:space:]]\|^\){\*}\ze[{"]/
      \ contains=tclExpand nextgroup=pdlDictBraces,tclString
syntax region pdlDictBraces contained transparent start=/{/ end=/}/
      \ contains=pdlDictBraces,pdlMessageEscape,pdlDictDigits
syntax match pdlDictDigits contained transparent /\<0[bBxX]\ze\w/ contains=pdlNumber
syntax keyword pdlCommand iPulseClock iEvent
      \ contained nextgroup=@pdlOperand skipwhite
syntax cluster pdlPortArg contains=pdlPortTarget,pdlPortContinue
syntax cluster pdlOuterPortArg contains=pdlOuterPortTarget,pdlOuterPortContinue
syntax cluster pdlOuterPortData contains=@pdlOperand,pdlOuterPortValue,pdlOuterPortDataContinue
syntax cluster pdlPortData contains=@pdlOperand,pdlPortValue,pdlPortDataContinue
syntax keyword pdlCommand iSuspendPdlRetargeting iResumePdlRetargeting
      \ contained
syntax keyword pdlCommand iGoToTapState contained nextgroup=@pdlOuterTapState skipwhite
syntax cluster pdlTapState contains=pdlConstant,tclString,pdlTapContinue
syntax cluster pdlOuterTapState contains=pdlOuterConstant,tclString,pdlOuterTapContinue
execute 'syntax match pdlOuterConstant contained transparent excludenl /\%(IDLE\|IRPAUSE\|DRPAUSE\)'
      \ . s:bareEnd . '/ contains=pdlConstant'
syntax keyword pdlConstant contained IDLE IRPAUSE DRPAUSE
syntax keyword pdlCommand iProc iTopProc contained nextgroup=pdlDefinitionGap
syntax keyword pdlCommand iCall contained containedin=pdlOuterCallArgs,pdlBracedCallArgs,pdlCallArgs nextgroup=@pdlProc skipwhite
" Give tclString a chance to match before skipwhite consumes the space
" that Tcl's opening-quote pattern needs. Keep spaces out of name groups.
syntax cluster pdlProc contains=pdlProcedure,pdlProcContinue,pdlGrouped,pdlValue,pdlProcPrefix,pdlProcSub
" IEEE 7.9.5 uses pairs for defaults. Level 1 can also brace the value.
" Look for the body opener so an omitted argument list in Origen examples
" leaves commands visible.
execute 'syntax match pdlFormals contained transparent /\%#=2' . s:gap . '\ze{/'
      \ . ' contains=tclLineContinue nextgroup=pdlFormalList'
" Match simple pairs directly, including escaped braces and Tcl variable
" references inside quotes. Deeper lists use the recursive pdlMessage.
let s:body = '}' . s:ws . '*{'
let s:pairStart = '{' . s:space . '\a\w*' . s:listSpace
" A leading name-value pair identifies a list before inspecting its contents.
let s:firstPair = s:space . s:pairStart
" To distinguish an omitted list from a braced call argument, check for
" the body or another pair across the line break. An open value continues
" unless the line ends a call. pdlMessage balances the actual nested data.
let s:tail = '.*\%(\n[^{;#]*\)\=}' . s:space . '}' . s:space
      \ . '\%(' . s:flat . s:space . '\)*' . s:body
let s:nextPair = '.*}\s*}\s*\r\=\n' . s:space . '{'
let s:nested = s:pairStart . s:space . '{'
      \ . '\%(' . s:tail . '\|' . s:nextPair . '\|\%(.*}\s*}\)\@!\)'
execute 'syntax region pdlFormalList contained transparent matchgroup=pdlFormalBrace'
      \ . ' start=/\%#=2{\ze\%(' . s:firstPair . '\|\%(\_[^{};#"]\|' . s:flat . '\)*'
      \ . '\%(' . s:body . '\|' . s:nested . '\)\)/ end=/}/'
      \ . ' contains=pdlFormal,pdlDefault,tclLineContinue nextgroup=pdlBodyOpen'
unlet s:body s:nested s:pairStart s:firstPair s:nextPair s:tail
syntax region pdlDefault contained transparent matchgroup=pdlFormalBrace start=/{/ end=/}/
      \ contains=pdlFormal,pdlDefaultNumber,tclVarRef,pdlQuotedDefault,tclLineContinue,pdlMessage,pdlMessageEscape
" Grouped digits in defaults are Tcl strings. Only bare digits start numbers.
syntax match pdlDefaultNumber contained transparent /\<\d/ contains=pdlNumber,tclNumber
" A quote starts a list element only at a word boundary. The enclosing
" braced argument list makes brackets and dollar signs literal here.
syntax region pdlQuotedDefault contained matchgroup=tclString start=/\%(^\|[[:space:]]\)\zs"/
      \ skip=/\\\\\|\\"/ end=/"/
" Level 1 can supply a Tcl word instead of a literal formal list.
execute 'syntax match pdlFormals contained transparent /\%#=2' . s:gap . '[$"[]/'
      \ . ' contains=tclVarRef,tclString,tclEmbeddedStatement,tclLineContinue nextgroup=pdlBodyOpen'
" A nested pair here is a default argument, not a braced call value.
syntax match pdlFormal contained transparent /\<[A-Za-z][A-Za-z0-9_.:]*/ contains=pdlName
" Balance a comment-led script even when nested inside catch_output.
execute 'syntax match pdlBodyOpen contained transparent /\%#=2' . s:ws . '*\ze{' . s:ws . '*#/'
      \ . ' contains=tclLineContinue nextgroup=pdlCommentBody'
syntax region pdlCommentBody contained transparent matchgroup=pdlFormalBrace
      \ start=/{/ end=/}/ contains=TOP
" A Tcl script starts a fresh command, unlike a braced data argument.
" Match forward from the keyword once, even for long conditions.
syntax keyword tclConditional try catch else finally containedin=tclEmbeddedStatement nextgroup=pdlBodyOpen
syntax keyword tclConditional if elseif containedin=tclEmbeddedStatement nextgroup=pdlCondition
syntax keyword tclRepeat while containedin=tclEmbeddedStatement nextgroup=pdlCondition
syntax keyword tclRepeat foreach containedin=tclEmbeddedStatement nextgroup=pdlLoopArgs
syntax keyword tclCommand lmap containedin=tclEmbeddedStatement nextgroup=pdlLoopArgs
" for takes scripts in positions one, three and four.
syntax keyword tclRepeat for containedin=tclEmbeddedStatement nextgroup=pdlBodyOpen,pdlTwoArgs,pdlForArgs
syntax keyword tclProcCommand proc containedin=tclEmbeddedStatement nextgroup=pdlProcArgs
syntax keyword tclCommand namespace nextgroup=pdlNamespace
" Count quoted words and escaped spaces once when locating a script body.
" A switch pattern can also be a literal list element. Only the command
" header treats bracketed substitutions as a single argument.
let s:quoted = '"\%(\_[^"\\]\|\\\_.\)*"'
let s:bare = '\%([^{}";\\[:space:]]\|\\[^\r]\)\+'
let s:arg = s:gap . '\%(' . s:flat . '\|' . s:quoted . '\|' . s:subcmd . '\|' . s:bare . '\)'
" Tcl switch alternates literal patterns and scripts, optionally in one list.
" Stop at an unfamiliar form so Tcl can handle computed arguments.
let s:caseFlags = '\%(' . s:gap . '-\%(nocase\|exact\|glob\|regexp\|\%(indexvar\|matchvar\)' . s:arg . '\)\)*'
execute 'syntax match pdlCaseHeader contained transparent /\%#=2' . s:caseFlags
      \ . '\%(' . s:gap . '--\)\=' . s:arg . s:gap . '/ contains=tclVarRef,tclString,'
      \ . 'tcltkSwitch,tclEmbeddedStatement,tclLineContinue nextgroup=pdlCaseList,pdlCasePattern'
let s:pattern = '\%(' . s:flat . '\|' . s:quoted . '\|' . s:bare . '\)' . s:listSpace . '\+'
execute 'syntax match pdlCasePattern contained transparent /\%#=2\%(\\\r\=\n[[:space:]]*\)*' . s:pattern . '\ze[{-]/'
      \ . ' contains=tclLineContinue nextgroup=pdlCaseArm'
execute 'syntax region pdlCaseList contained transparent matchgroup=pdlFormalBrace'
      \ . ' start=/\%#=2{\ze' . s:space . s:pattern . '[{-]/ end=/}/'
      \ . ' contains=tclLineContinue,pdlCasePattern,tclString'
" Only the enclosing list can resume patterns after a plain newline.
syntax match pdlCaseArm contained transparent /-/ nextgroup=pdlCasePattern skipwhite
syntax region pdlCaseArm contained transparent matchgroup=pdlFormalBrace start=/{/ end=/}/
      \ contains=TOP nextgroup=pdlCasePattern skipwhite
unlet s:caseFlags s:pattern s:bare
" Tk's widget regions would consume the rest of e.g. on error {message options}.
let s:body = '\ze' . s:gap . '{[[:space:]]*#/ contains=TOP nextgroup=pdlBodyOpen'
execute 'syntax match pdlCondition contained transparent /\%#=2' . s:arg . '\%(' . s:gap . 'then\)\=' . s:body
execute 'syntax match pdlTwoArgs contained transparent /\%#=2' . repeat(s:arg, 2) . s:body
let s:pairs = '\%(' . repeat(s:arg, 2) . '\)\+'
" Variable lists and braced input values are data. Only the loop body runs.
let s:loopBody = '\ze' . s:gap . '{/ contains=pdlMessage,pdlMessageEscape,tclLineContinue,tclString,tclVarRef,'
      \ . 'tclEmbeddedStatement nextgroup=pdlBodyOpen'
execute 'syntax match pdlLoopArgs contained transparent /\%#=2' . s:pairs . s:loopBody
" A Tcl procedure name can combine namespace qualifiers and substitutions.
let s:procName = s:gap . '\%(' . s:flat . '\|' . s:quoted . '\|\%(' . s:variable
      \ . '\|' . s:subcmd . '\|[^][{}";$\\[:space:]]\|\\[^\r]\)\+\)'
execute 'syntax match pdlProcArgs contained transparent /\%#=2' . s:procName . s:arg . s:loopBody
" Balance braced formals separately so nested defaults stay literal.
execute 'syntax match pdlProcArgs contained transparent /\%#=2' . s:procName . s:gap
      \ . '\ze{/ contains=tclLineContinue,tclString,tclVarRef,tclEmbeddedStatement nextgroup=pdlProcFormals'
unlet s:procName s:flat s:quoted s:subcmd
syntax match pdlProcFormals contained transparent /{/ contains=pdlProcList nextgroup=pdlBodyOpen
syntax region pdlProcList contained transparent start=/{/ end=/}/ contains=pdlProcList,pdlMessageEscape
" Only the script filter evaluates its last argument. Other filters take patterns.
for s:prefix in ['pdl', 'pdlOuter']
  execute 'syntax match ' . s:prefix . 'DictOp contained transparent /\%#=2' . s:gap . 'filter\ze'
        \ . s:arg . s:gap . '\%(key\|value\)' . s:gap . '/ contains=tclLineContinue nextgroup=' . s:prefix . 'DictArgs'
endfor
unlet s:prefix
execute 'syntax match pdlDictScript contained transparent /\%#=2' . s:gap
      \ . '\%(\%(for\|map\)' . repeat(s:arg, 2) . '\|with\%(' . s:arg . '\)\+'
      \ . '\|update' . s:arg . s:pairs . '\|filter' . s:arg . s:gap . 'script' . s:arg . '\)' . s:loopBody
unlet s:pairs s:loopBody
execute 'syntax match pdlForArgs contained transparent /\%#=2' . repeat(s:arg, 3) . s:body
execute 'syntax match pdlNamespace contained transparent /\%#=2' . s:gap . 'eval' . s:arg . s:body
" Require the preceding brace but let it end the previous script.
execute 'syntax match pdlHandler transparent containedin=tclEmbeddedStatement /\%#=2}'
      \ . s:gap . '\%(on\|trap\)' . repeat(s:arg, 2) . substitute(s:body, '/', '/lc=1', '')
unlet s:arg s:body
" A comment can end after zero or more complete escape pairs.
let s:commentEnd = ' end=/\%#=2[\\\r]\@1<!\%(\\\\\)*\r\=$/ contains=tclTodo,@Spell'
" Consume escaped separators before the comment and string rules.
syntax match pdlEscapedSeparator transparent /\\\%([][\\;]\|[[:space:]]["{]\)/ contains=NONE containedin=tclEmbeddedStatement
" Continued arguments may start with # or a command name. A command after
" a semicolon, opening bracket, body opener or blank line is still fresh.
syntax match pdlDataContinue transparent /\%#=1\\\%([^;[{[:space:]][[:space:]]*\\\)\@<=\r\=\n\%([[:space:]]*\\\r\=\n\)*[[:space:]]*\%(#[A-Za-z0-9_.:-]*\|\%(::\)\=i\%(Write\|ForcePort\|ComparePort\)\>\)/
      \ contains=tclLineContinue containedin=tclEmbeddedStatement
" A leading # in a braced data word such as {# ok} is literal.
execute 'syntax region tclComment containedin=tclEmbeddedStatement start=/^[[:space:]]*#/ start=/;[[:space:]]*#/hs=s+1' . s:commentEnd
" Inside a substitution Tcl must see each opening bracket to pair the closing one.
execute 'syntax region tclComment contained containedin=tclEmbeddedStatement,pdlBareScript start=/\%#=1#\%(\[[[:space:]]*#\)\@<=/' . s:commentEnd
" The outer Tcl parser balances braces even in a script's comments.
let s:bracedEnd = ' end=/\%#=1[{\\]\|\ze}\|$/ contains=tclTodo,@Spell,pdlCommentPair,pdlMessageEscape,pdlCommentContinue'
syntax match pdlCommentContinue contained transparent /\\\r\=\n/ contains=NONE
syntax region pdlCommentPair contained transparent start=/{/ excludenl end=/[{}\\]\|$/
      \ contains=pdlCommentPair,pdlMessageEscape,pdlCommentContinue,tclTodo,@Spell
execute 'syntax region tclComment contained containedin=' . s:bodies
      \ . ' start=/^[[:space:]]*#/ start=/;[[:space:]]*#/hs=s+1' . s:bracedEnd
execute 'syntax region tclComment contained containedin=pdlCatchBody,pdlOuterCatchBody,pdlCommentBody,pdlCaseArm'
      \ . ' start=/\%#=1#\%({[[:space:]]*#\)\@<=/' . s:bracedEnd
unlet s:commentEnd s:bracedEnd s:bodies
" skipwhite plus skipnl can cross a whitespace-only line. A backslash
" escapes just one newline, so require a word on that next physical line.
for [s:continuation, s:target] in [['pdlProcContinue', 'pdlProc'], ['pdlNameContinue', 'pdlOperand'],
      \ ['pdlOuterLevelContinue', 'pdlOuterLevelArg'],
      \ ['pdlLevelContinue', 'pdlLevelArg'],
      \ ['pdlPortContinue', 'pdlPortArg'], ['pdlOuterPortContinue', 'pdlOuterPortArg'],
      \ ['pdlPortDataContinue', 'pdlPortData'], ['pdlOuterPortDataContinue', 'pdlOuterPortData'],
      \ ['pdlListContinue', 'pdlListArgs'], ['pdlOuterListContinue', 'pdlOuterListArgs'],
      \ ['pdlOuterPrefixContinue', 'pdlOuterPrefixArg'],
      \ ['pdlPrefixContinue', 'pdlPrefixArg'], ['pdlScopeContinue', 'pdlScopeArg'],
      \ ['pdlOuterScopeContinue', 'pdlOuterScopeArg'],
      \ ['pdlAfterContinue', 'pdlAfterArg'], ['pdlOuterAfterContinue', 'pdlOuterAfterArg'],
      \ ['pdlModeContinue', 'pdlModeArg'], ['pdlOuterModeContinue', 'pdlOuterModeArg'],
      \ ['pdlOuterScanContinue', 'pdlOuterScanData'],
      \ ['pdlBooleanContinue', 'pdlBooleanArg'],
      \ ['pdlOuterTapContinue', 'pdlOuterTapState'],
      \ ['pdlTapContinue', 'pdlTapState'], ['pdlScanContinue', 'pdlScanData']]
  " Tcl also accepts VT, FF and CR between words. Never skip a plain newline.
  execute 'syntax match ' . s:continuation . ' contained transparent /[\x0b\x0c\r]\+/'
        \ . ' contains=NONE nextgroup=@' . s:target . ' skipwhite'
  execute 'syntax match ' . s:continuation . ' contained transparent /\\\r\=\ze\n\s*[^ \t\r]/'
        \ . ' contains=tclLineContinue nextgroup=@' . s:target . ' skipwhite skipnl'
endfor
unlet s:continuation s:target
syntax cluster pdlOperand contains=pdlName,pdlNameContinue,pdlValue,pdlGrouped,pdlHashArg
" IEEE 7.6(k). A hash within a command is data even in column one after continuation.
syntax match pdlHashArg contained transparent /#[A-Za-z0-9_.:-]*/ contains=NONE
      \ nextgroup=@pdlOperand skipwhite
" Match the opener only. The contained region owns the closing delimiter
" and all nested text, then nextgroup resumes the outer argument list.
" An embedded brace is literal. The expansion prefix {*} starts a new
" grouping position even without an intervening space.
syntax match pdlGrouped contained transparent /\%#=1\%(^\|[[:space:]]\|{\*}\)\@3<={/
      \ contains=pdlMessage nextgroup=@pdlOperand skipwhite
syntax match pdlGrouped contained transparent /\%#=1[[:space:]]\="/ contains=tclString nextgroup=@pdlOperand skipwhite
" Keep digit-led ranges with pdlIndex. A Tcl command can itself be computed.
" A variable command ends at a word boundary. A colon after $hi starts a range.
let s:subStart = '[[:space:]]*\%(\h\|[#[{"]\|::\h\|\\\=\r\=\n\|'
      \ . s:variable . '\%([];[:space:]]\|\\\=\r\=\n\)\)'
execute 'syntax match pdlGrouped contained transparent /\%#=2\[\ze' . s:subStart . '/'
      \ . ' contains=tclEmbeddedStatement nextgroup=pdlOperandJoin,pdlIndex,@pdlOperand skipwhite'
" A path separator must touch the closing delimiter of the substitution.
syntax match pdlOperandJoin contained transparent /[])]\@1<=\%(\.\|:\+\)/ nextgroup=@pdlOperand
" A sign at the start of a Tcl word is distinct from the operator in 1+2.
syntax match pdlValue contained transparent /\%#=1[+-]\%([^[:space:]][+-]\)\@2<!\ze\.\=\d/
      \ contains=NONE nextgroup=pdlValue
" Only the enclosing command knows which delimiter ends a numeric word.
let s:numberWord = '\d\%([^[:space:]+-]\d\|[^[:space:]][+-]\d\)\@3<!\w*'
execute 'syntax match pdlValue contained transparent /\%#=1\<\%(' . s:numberWord . '[]}]\)\@!\d\w*/'
      \ . ' contains=pdlNumber,tclNumber nextgroup=@pdlOperand skipwhite'
" Check the boundary before scanning the suffix. Without the atomic
" group Vim retries the entire suffix at every dot of a long path.
" Leave index separators to pdlIndex and fractions like -.5e-2 to Tcl.
syntax match pdlValue contained transparent /\%#=1\%([[:space:]+-]\@1<=\)\@>\d*[.:_()][.:()[:alnum:]_]*/
      \ contains=tclNumber,pdlNumber nextgroup=@pdlOperand skipwhite
" Generated Tessent paths mix static names with scalars, simple array
" references, dictionary lookups and scope queries. Tcl owns each substitution.
syntax cluster pdlSubstitution contains=tclVarRef,tclEmbeddedStatement,tclNumber,pdlNumber
" A namespace or static suffix can follow a closing delimiter. Inside
" $ns::var the word boundary before var still belongs to the variable.
let s:more = '\%(\.\|[]})]\@1<=\%(::\+\|\<\)\|\ze[$[]\)'
" Include the array opener so pdlArrayKey can extend this match. A
" parenthesis after a braced variable belongs to the surrounding word.
let s:reference = '\$\%({[^}]*}\|' . s:varName . '\)'
execute 'syntax match pdlValue contained transparent /\%#=2' . s:reference . '\%(}\@1<!(\|\.\|:\+\)\=/'
      \ . ' contains=@pdlSubstitution nextgroup=pdlOperandJoin,pdlIndex,@pdlOperand skipwhite'
execute 'syntax match pdlProcPrefix contained transparent /\%#=2' . s:reference . s:more . '/'
      \ . ' contains=@pdlSubstitution nextgroup=@pdlProc'
" Tcl substitutions can span lines and contain spaces. Stop at the end
" of the outer name so a definition resumes with formals rather than operands.
execute 'syntax match pdlDefinitionGap contained transparent /\%#=2' . s:gap . '/'
      \ . ' contains=tclLineContinue nextgroup=pdlDefinition'
" Include the gap so tclString sees the character before the opening quote.
execute 'syntax match pdlDefinitionGap contained transparent /\%#=2' . s:gap . '"/'
      \ . ' contains=tclLineContinue,tclString nextgroup=pdlFormals,pdlBodyOpen'
" Match a brace only after the gap. Avoid retrying pdlMessage at every
" space before a quote, and leave {*} expansions to Tcl.
syntax match pdlDefinition contained transparent /{\%(\*}\)\@!/
      \ contains=pdlMessage nextgroup=pdlFormals,pdlBodyOpen
execute 'syntax region pdlDefinition contained transparent start=/[A-Za-z$[]\|::/'
      \ . ' end=/' . s:argumentEnd . '/ contains=pdlProcedure,pdlValue,pdlProcPrefix,pdlProcSub '
      \ . 'nextgroup=pdlFormals,pdlBodyOpen'
" A suffix after a Tcl substitution can start with a digit or underscore.
" Define it after pdlValue so an adjacent digit stays part of the name.
let s:word = '\<\%([A-Za-z]\|[]})]\@1<=[0-9_]\)[A-Za-z0-9_.:]*'
syntax match pdlProcedure contained /::\ze[A-Za-z$[]/ nextgroup=@pdlProc
" Scan the path once, including a separator in forms like unit.$name.
" After skipwhite, only an adjacent substitution continues the procedure.
execute 'syntax match pdlProcedure contained /\%#=1' . s:word
      \ . '\%(\>\|\ze[$[]\)/ nextgroup=pdlProcSubst,@pdlOperand skipwhite'
syntax match pdlProcSubst contained transparent /\%#=1[$[]\%([[:space:]][$[]\)\@2<!/me=s nextgroup=@pdlProc
execute 'syntax match pdlName contained /\%#=1' . s:word . '/ nextgroup=pdlIndex,@pdlOperand skipwhite'
" Resume the procedure only when its suffix touches the substitution.
execute 'syntax match pdlProcSub contained transparent /\%#=2\$' . s:varName . '(/'
      \ . ' contains=tclVarRef nextgroup=pdlProcJoin,pdlIndex,@pdlOperand skipwhite'
unlet s:reference s:varName
syntax match pdlProcSub contained transparent /\[/ contains=tclEmbeddedStatement
      \ nextgroup=pdlProcJoin,@pdlOperand skipwhite
execute 'syntax match pdlProcJoin contained transparent /[])]\@1<=' . s:more . '/ nextgroup=@pdlProc'
unlet s:more s:word s:ws
execute 'syntax match pdlLevelOption contained excludenl /[^[:space:]]\@1<!-level' . s:wordEnd . '/'
      \ . ' nextgroup=@pdlLevelValue skipwhite'
" Let Tcl finish one word, including grouped text and substitutions. Only a
" port target can introduce a scalar X/Z. A list continues with another item.
" Let the contained escape extend the word at each backslash instead of
" searching past every remaining escape for the final word boundary.
let s:outerWordEnd = '\ze\%([};[:space:]]\|\\\=\r\=$\)'
for [s:group, s:target, s:end] in [['pdlPortTarget', 'pdlPortData', s:argumentEnd],
      \ ['pdlOuterPortTarget', 'pdlOuterPortData', s:outerWordEnd],
      \ ['pdlOuterListItem', 'pdlOuterListArgs', s:outerWordEnd], ['pdlListItem', 'pdlListArgs', s:argumentEnd]]
  execute 'syntax region ' . s:group . ' contained transparent start=/\s\=\%([^]};\\[:space:]]\|\\[^\r]\)/'
        \ . ' excludenl end=/\%#=1\\\ze[^\r]\|' . s:end . '/ contains=@pdlOperand,pdlMessageEscape,pdlBracketRun,pdlWordIndex'
        \ . ' nextgroup=@' . s:target . ' skipwhite'
endfor
unlet s:argumentEnd s:outerWordEnd s:group s:target s:end
" Leave the final escape for a possible vector index.
syntax match pdlBracketRun contained transparent /\%#=2\%(\\\[\)\+\ze\\\[/ contains=NONE
execute 'syntax match pdlPortValue contained excludenl /[XZ]' . s:wordEnd . '/'
execute 'syntax match pdlOuterPortValue contained transparent excludenl /[XZ]' . s:bareEnd . '/ contains=pdlPortValue'
execute 'syntax match pdlPrefixReset contained /[^[:space:]]\@1<!-' . s:wordEnd . '/'
" Keep Shell switches local to their query so -in and -error remain Tcl data elsewhere.
let s:shell = 'error warning info note screen_only abort display config_object output result tee default boolean_default'
      \ . ' partition in in_wrapper in_wrappers silent hierarchical count type filter regexp nocase'
      \ . ' name id file_name time_unit number_format reference_name reference_object'
      \ . ' parent_name parent_object value_id value_as_list is_specified has_inherited_default'
      \ . ' id_count value_count exists root_name root_object leaf_name base_name meta_name meta_object'
      \ . ' meta_id partition_name default_value comment tolower toupper object'
      \ . ' of_module of_modules parent_of_instances below_instances of_instances of_pins'
      \ . ' parameterized_views_of_modules from_object_name from_object_names language remove_escaping'
      \ . ' overridden source source_type freq_multiplier freq_divider period traversed_pins error_list'
      \ . ' icl top_config_dictionary created_from_tcd created_from_icl'
      \ . ' timeplate_name tester_period cycles tck_ratio initial_ireset active_scan_interfaces'
      \ . ' network_end_state tap_start_state tap_end_state saved design_name mode_name pattern_id'
      \ . ' begin_pattern end_pattern sim_monitor warmup_pattern_cnt scan_unload_values diag_mode'
execute 'syntax match pdlShellOption contained excludenl /\%#=1[^[:space:]]\@1<!-\%('
      \ . join(split(s:shell), '\|') . '\)' . s:wordEnd . '/'
execute 'syntax match pdlOuterShellOption contained transparent excludenl /-\a\w*' . s:bareEnd . '/ contains=pdlShellOption'
unlet s:shell
" IEEE 7.7 vector_id has one or two indices. Tcl may escape literal brackets.
" Testing the word boundary at $ must not extend a port or list argument.
let s:index = '\%(\d\+\|0[xX][0-9a-fA-FxX]\+\|0[bB][01xX]\+\|\%(0[bBxX]\)\=' . s:variable . '\)'
let s:range = s:index . '\%(:' . s:index . '\)\='
" Leave a bare ] after \[ for an enclosing Tcl substitution. If no script
" ends there, resume the operand, port or list at the literal bracket.
syntax match pdlIndexClose contained transparent /\%#=1\%(\\]\|[[:space:]]\)\@2<!]\%(\.\|::\)\=/
      \ nextgroup=pdlIndexSuffix,@pdlOperand skipwhite
" After a computed upper bound the suffix is known only at the close.
" Keep adjacent text in this word, leaving escapes and substitutions to Tcl.
syntax match pdlIndexSuffix contained transparent /]\@1<=[^][};$\\[:space:]]\+/
      \ contains=NONE nextgroup=@pdlOperand skipwhite
let s:indexMatch = ' contained transparent excludenl contains=tclNumber,pdlNumber,tclVarRef,pdlIndexSub /\%#=2'
" Let Tcl balance the command before checking the rest of the range.
syntax match pdlIndexSub contained transparent /[(:[]\@1<=\[/ contains=tclEmbeddedStatement
" A bare ] may close a substitution. Check for a path or word boundary
" after it without consuming it or setting the end of the match with \ze.
let s:indexEnd = '\%(\.\|::\|[]};[:space:]]\|\\\=\r\=$\)'
let s:escapedClose = '\%(\\\]\|\%(]' . s:indexEnd . '\)\@=\)'
" After Tcl balances a computed endpoint, consume extra fields together.
" Only a single remaining number at a real boundary is a lower bound.
syntax match pdlIndexData contained transparent /\%(:\d\w*\)\+\ze\%(:\|\\\=]\|)\)/ contains=NONE
execute 'syntax match pdlLowerBound contained transparent /:\d\w*\ze\%(\\\=]\|)\)'
      \ . s:indexEnd . '/ contains=tclNumber,pdlNumber'
syntax match pdlLastIndexSub contained transparent /:\%(0[bBxX]\)\=\[/
      \ contains=pdlNumber,tclEmbeddedStatement nextgroup=pdlIndexData
" skipwhite can reach a separate Tcl word. An escaped [ only indexes
" a target when the backslash touches it.
for [s:kind, s:open, s:close] in [['Square', '\[', '\]'], ['Round', '(', ')'],
      \ ['Escaped', '[[:space:]]\@1<!\\\[', s:escapedClose]]
  let s:next = ' nextgroup=' . (s:kind ==# 'Escaped' ? 'pdlIndexClose,pdlIndexSuffix,' : '') . '@pdlOperand skipwhite'
  let s:commandIndex = '\%(0[bBxX]\)\=\['
  if s:kind ==# 'Round'
    " A bare ) can end an unfinished key such as $regs([unfinished).
    " Accept a Tcl opener before it, or a close/continuation before the
    " next opening bracket. A later operand like [expr 0] cannot close it.
    " Try the nearest bracket first on adjacent command substitutions.
    let s:guard = '\ze\%([^][]*\%(\]\|\\\r\=$\)\|[^)]\{-}\%([[({"\\]\|$\)\)'
    execute 'syntax match pdlKeySub contained transparent /\%#=1\[' . s:guard . '/ contains=tclEmbeddedStatement'
    let s:commandIndex .= s:guard
    unlet s:guard
  endif
  " A leading [[ can also compute the Tcl command name. pdlGrouped already
  " balances both brackets in that case, including a following path.
  let s:first = '\%(' . (s:kind ==# 'Square' ? '0[bBxX]\[' : s:commandIndex) . '\|' . s:deepKey . '\)'
  let s:regionClose = s:close
  let s:region = 'pdlIndex'
  if s:kind ==# 'Escaped'
    " Leave a bare ] to Tcl or pdlIndexClose.
    let s:regionClose = '\\]'
    " Only run the large Tcl pattern for indices containing a substitution.
    execute 'syntax match pdlIndex contained transparent /\%#=2\%(' . s:open
          \ . '\%(' . s:index . ':\)\=' . s:first . '\)\@=/ nextgroup=pdlComputedIndex,pdlIndexWord'
    " For literal text inherit the command's rules for the upper bound.
    " Leave the colon in place so the substitution isn't a new operand.
    execute 'syntax match pdlIndexWord contained transparent /\%#=2\\\[' . s:index
          \ . '/ nextgroup=pdlCallContinue,@pdlOperand skipwhite'
    " A complete flat lower bound needs no nested command preview.
    execute 'syntax match pdlIndex' . s:indexMatch . s:open . s:index
          \ . ':\%(0[bBxX]\)\=\[[^][{}"\\]*]' . s:close . '\%(\.\|::\|' . s:wordEnd . '\)/' . s:next
    let s:region = 'pdlComputedIndex'
    " When the lower bound has a literal suffix let pdlCallWord own the
    " whole argument, including radix prefixes, substitutions and escapes.
    " A bracket inside quoted or braced Tcl data does not end a command.
    " Skip nested lists with adjacent closing braces as a single field.
    let s:data = '\%([^{}\\]\|\\.\)'
    let s:list = '{\%(' . s:data . '\|\%({' . s:data . '*\)\+}\+\)*}'
    let s:list = '{\%(' . s:data . '\|' . s:list . '\)*}'
    let s:quoted = '\%([^"\\]\|\\.\)*'
    let s:atom = '\%([^][{}"\\]\|\\.\|' . s:list . '\|"' . s:quoted . '"\)'
    " Balance up to 64 levels of general Tcl data.
    " A later argument like +1]]tail must not extend a complete range.
    let s:preview = '\[' . s:atom . '*]'
    for s:depth in range(63)
      let s:preview = '\[\%(' . s:atom . '\|' . s:preview . '\)*]'
      if s:depth == 1
        let s:short = s:preview
      elseif s:depth == 6
        let s:operand = s:preview
        " Inside the 56 outer calls, balance to depth 512 before trying
        " blocks. Allow simple lists and quotes at every level so a
        " braced leaf cannot send a short chain to the greedy fallback.
        let s:inner = '\[\%([^][{}"\\]\|\\.\|{[^{}\\]*}\|"[^"\\]*"\|'
        let s:balanced = repeat(s:inner, 456) . '\[' . s:atom . '*]' . repeat('\)*]', 456)
        " Keep the outer calls balanced when a long run surrounds this
        " eight-level core. Skip simple opens and closes in blocks of
        " eight so a later signed word cannot supply just two closes.
        let s:opens = '\%(\%(\[[^][{}"\\]*\)\{8}\)\+'
        let s:closes = '\%(\%(\%(' . s:atom . '\|' . s:operand . '\)*]\)\{8}\)\+'
        let s:preview = '\%(' . s:operand . '\|' . s:balanced . '\|'
              \ . s:opens . s:operand . s:closes . '\)'
        unlet s:inner s:balanced s:opens s:closes
      endif
    endfor
    " Balance calls on complete lines so a literal [ in a list cannot
    " consume the vector close and continue into an unrelated command.
    let s:line = '\%(\s*#\)\@!\%(' . s:atom . '\|' . s:short . '\)*'
    " Beyond the balanced preview, follow runs of calls and their operands.
    " A later argument or command may contain ]] too. Follow operators
    " and their operands, keeping a nested substitution together even
    " when another command follows it inside the same expression.
    let s:mathOp = '\%([-+*/%&|^<>=!?:(),~]\|\<\%(eq\|ne\|in\|ni\)\>\)'
    let s:mathArg = '\%([.0-9][[:alnum:]_.]*\|\h\w*(\|' . s:variable
          \ . '\|' . s:list . '\|"' . s:quoted . '"\|' . s:operand . '\%(;\s*\h\w*\s\+\)\=\)'
    let s:math = '\s*\%(' . s:mathOp . '\s*\%(' . s:mathArg . '\s*\)*\)*'
    let s:chain = '\%(\[' . s:atom . '*\)\{9,}\%(]' . s:math . '\)*]'
    " Require a range delimiter before committing to a match. A list
    " could otherwise absorb the closing brace of an enclosing script.
    let s:single = '\%(\%(' . s:preview . '\|' . s:chain . '\)\%(:\%(:\)\@!\|\\\=]\)\)\@>'
    let s:lines = '\%(\%(' . s:line . '\\\=\n\|\s*#.*\n\)\{1,8}\)\='
    let s:plain = '\%(\%([^][{}"\\#]*\\\=\n\)\{1,64}\)\='
    " A braced expression can itself contain a list on any line.
    let s:field = '\%(' . s:data . '\|{[^{}]*}\)*'
    let s:block = '{' . s:field . '\%(\n' . s:field . '\)\{1,16}}'
          \ . '\|"' . s:quoted . '\%(\n' . s:quoted . '\)\{1,16}"'
    " A complete command on this line takes priority. Otherwise an
    " adjacent run of braces could absorb the enclosing procedure.
    let s:multi = '\%(' . s:operand . '\)\@!\[' . s:plain . s:lines
          \ . '\%(' . s:line . '\%(\[' . s:line . '\)\='
          \ . '\%(\\\=\n\|\%(' . s:block . '\)\n\=\)\|\s*#.*\n\)' . s:line . ']\+'
    let s:literalTail = '\%(\\]\)\@!' . s:indexEnd . '\@!'
    let s:commandIndex = '\%(0[bBxX]\)\=\%(' . s:single . s:literalTail . '\|'
          \ . s:multi . '\%(:\%(:\)\@!\|\\\=]' . s:literalTail . '\)\)\@!\['
    unlet s:operand s:single
    unlet s:data s:list s:quoted s:atom s:preview s:depth s:mathOp s:mathArg s:math s:chain s:literalTail
    unlet s:line s:lines s:plain s:short s:field s:block s:multi
  endif
  " Keep the closing bracket inside the index. A separate nextgroup loses
  " it to the surrounding port target or list item after a substitution.
  execute 'syntax region ' . s:region . ' contained transparent start=/\%#=2' . s:open
        \ . '\ze\%(' . s:first . '\|' . s:index . ':\%(' . s:commandIndex . '\|' . s:deepKey . '\)\)/'
        \ . ' excludenl end=/' . s:regionClose . '\%(\.\|::\)\=\|\ze[]};[:space:]]\|$/'
        \ . ' contains=tclNumber,pdlNumber,tclVarRef,pdlIndexSub,pdlIndexData,pdlLowerBound,pdlLastIndexSub' . s:next
  " Give the common literal and variable forms priority over substitutions.
  let s:vector = s:open . s:range . s:close
  execute 'syntax match pdlIndex' . s:indexMatch . s:vector . '\%(\.\|::\|' . s:wordEnd . '\)/' . s:next
  " Only a complete index can hide ] inside a word such as arr[0].pin.
  " The bracket in [list arr].pin belongs to the Tcl substitution.
  if s:open !=# '('
    execute 'syntax match pdlWordIndex contained transparent /\%#=2' . s:vector
          \ . '/ contains=tclNumber,pdlNumber,tclVarRef'
  endif
endfor
unlet s:indexEnd s:escapedClose s:regionClose s:region s:deepKey
unlet s:index s:range s:open s:close s:vector s:kind s:first s:indexMatch s:next s:commandIndex
execute 'syntax match pdlConstant /\<STD_1687_2014' . s:bareEnd . '/'
execute 'syntax match pdlConstant contained containedin=tclEmbeddedStatement,pdlBareScript /\<STD_1687_2014' . s:wordEnd . '/'
syntax match pdlNumber /\%#=1\<0[xX][0-9a-fA-FxX]\+\>/ containedin=tclEmbeddedStatement
" Tessent port vectors also use z for high impedance.
syntax match pdlNumber /\%#=1\<0[bB][01xXzZ]\+\>/ containedin=tclEmbeddedStatement
" The literal-bracket check below takes priority over this scan prefix.
syntax match pdlOuterVector contained transparent /0[bBxX]/ contains=pdlNumber
" Tcl also matches decimal and hexadecimal prefixes. Mask both matches
" before a literal bracket and let a bracketed script keep its number.
let s:numberEnd = '/\%#=1\<' . s:numberWord . '\ze]/'
execute 'syntax match pdlBareInteger transparent ' . s:numberEnd . ' contains=NONE'
      \ . ' containedin=pdlOuterDictArgs,pdlOuterTextArgs,pdlOuterListItem,pdlOuterPortTarget,pdlOuterScanArgs,'
      \ . 'pdlOuterDataArgs,pdlOuterShellArgs'
" Start both matches with a literal dash so Vim can skip ordinary text.
" me=s leaves the dash for pdlOption. The later scope match takes priority.
" Outside get_icl_scope, consume its switches as data so iCall and iPrefix
" cannot start a command in the middle of a word.
let s:scopeOption = 'i\%([Cc]all\|Prefix\)'
execute 'syntax match pdlOption contained /[^[:space:]]\@1<!-' . s:scopeOption . s:wordEnd . '/'
execute 'syntax match pdlSwitch transparent /\%#=1-\a\w*' . s:bareEnd . '/me=s contains=NONE nextgroup=pdlOption'
syntax match pdlInnerSwitch contained transparent /\%#=1-\a/me=s contains=NONE nextgroup=pdlOption
      \ containedin=tclEmbeddedStatement,pdlBareScript,pdlWriteArgs,pdlPortArgs,pdlClockArgs,pdlScanArgs
execute 'syntax match pdlSwitch transparent /\%#=1-' . s:scopeOption . '\>/ contains=NONE containedin=tclEmbeddedStatement'
" Resume the call argument list after the complete bare word.
" Leave signs on numbers, including Tcl fractions, to pdlValue.
" Complete switch spellings get priority below.
" In level 1, a backslash can keep spaces and semicolons inside the word.
" Let pdlIndex claim escaped vector indices and leave continuations alone.
syntax match pdlCallCR contained transparent /\\\r\ze./ contains=NONE
" Cross the newline after escape pairs, leaving any indentation for
" pdlGrouped to recognize a quoted operand. Never cross a blank line.
syntax match pdlCallContinue contained transparent /\\\r\=\n\ze\s*[^ \t\r]/
      \ contains=tclLineContinue nextgroup=@pdlOperand skipwhite
for s:p in ['pdlOuter', 'pdlBraced', 'pdl']
  " A literal delimiter may start a word or follow a substitution.
  " Leave ]. and ]:: for the path matcher below.
  execute 'syntax region pdlCallWord contained transparent containedin=' . s:p . 'CallArgs start=/\%#=1\<'
        \ . s:numberWord . '\ze[' . s:callSuffix[s:p] . ']/ start=/\%#=1\\\ze\%([^\r]\|\r.\)/'
        \ . ' start=/\%#=1\%(]\%(\.\|::\)\)\@![' . s:callSuffix[s:p] . ']/'
        \ . ' start=/\%#=1[' . s:callPunct . ']\%([[:space:]][+-]\)\@2<!/'
        \ . ' start=/\%#=1[+-]\%(\.\=\d\)\@!/'
        \ . ' start=/\%#=1{\%([^[:space:]]{\)\@2<=/'
        \ . ' excludenl' . s:wordStops[s:p] . (s:p ==# 'pdlBraced' ? ',pdlCallBrace' : '')
        \ . ',pdlCallCR nextgroup=pdlCallNames,pdlCallContinue,@pdlOperand skipwhite'
endfor
" The outer script balances literal braces across words and commands.
" A separator starts a new command without closing the literal pair.
syntax region pdlCallBrace contained transparent start=/{/ end=/}/
      \ contains=pdlCallBrace,pdlName,@pdlSubstitution,pdlMessageEscape,pdlCallContinue,pdlShellLiteral,pdlQuotedWord,pdlCallScript
syntax region pdlCallScript contained transparent start=/;\|^[^}]/ end=/\ze}/ contains=TOP
" A literal ] can introduce a path even without a preceding pdlIndex.
syntax match pdlIndexClose contained transparent /]\%(\.\|::\)/
      \ containedin=pdlOuterCallArgs,pdlBracedCallArgs nextgroup=@pdlOperand skipwhite
" Consume a simple escaped tail in one match. Substitutions and closing
" delimiters still need the surrounding region's Tcl context.
syntax match pdlCallWord contained transparent containedin=pdlOuterCallArgs,pdlBracedCallArgs,pdlCallArgs
      \ /\%#=1\\[;[:space:]]\w\+\ze[;[:space:]]/ contains=NONE nextgroup=@pdlOperand skipwhite
unlet s:p s:callSuffix s:callPunct
execute 'syntax match pdlInnerInteger contained transparent ' . s:numberEnd . ' contains=pdlNumber,tclNumber'
      \ . ' containedin=pdlBareScript,tclEmbeddedStatement,pdlCallArgs,pdlWriteArgs,pdlPortArgs,pdlClockArgs,pdlScanArgs,pdlListItem,pdlPortTarget'
" A braced script can end immediately after a list element or scan count.
execute 'syntax match pdlInnerInteger contained transparent /\%#=1\<' . s:numberWord . '\ze}/'
      \ . ' contains=pdlNumber,tclNumber containedin=pdlOuterListItem,pdlOuterScanArgs,pdlOuterPortTarget'
unlet s:numberEnd s:numberWord s:wordStops
" Leave computed digits to Tcl, including global commands like [::format].
execute 'syntax match pdlNumber contained /\%#=2\<0[bBxX]\ze\%(\$\%(\w\|[({]\|::\)\|\['
      \ . s:subStart . '\)/ containedin=tclEmbeddedStatement nextgroup=tclEmbeddedStatement'
unlet s:subStart
" IEEE 7.7 uses e-. Tessent iRunLoop also uses E+ and E-.
let s:time = '\d\+\%(\.\d\+\%([eE][+-]\d\+\)\=\)\='
let s:unit = '[afpnum]\=s'
let s:duration = '\<' . s:time . s:unit . '\>'
execute 'syntax match pdlNumber excludenl /\%#=1' . s:duration . s:bareEnd . '/'
execute 'syntax match pdlNumber contained excludenl /\%#=1' . s:duration . s:wordEnd
      \ . '/ containedin=tclEmbeddedStatement,pdlBareScript,pdlClockArgs'
let s:option = 'syntax match pdlOption contained excludenl /\%#=1[^[:space:]]\@1<!-'
let s:optionEnd = s:wordEnd . '/'
execute s:option . s:tag . s:optionEnd
execute s:option . '\%(iProcNameSpace\|ir\|chain\|source\|sck\)' . s:optionEnd
      \ . ' nextgroup=@pdlOperand skipwhite'
execute s:option . 'version' . s:optionEnd . ' nextgroup=pdlExpansion,pdlMessage'
let s:options = 'sync si so stable'
      \ . ' together freqMultiplier freqDivider tck time begin end'
      \ . ' bin hex dec clear quit LastWrittenValue LastReadValue LastMiscompareValue'
let s:tessent = 'after ignore_when_value_already_present'
      \ . ' end_in_pause persistent skip_model_state_simulation error_on_conflict release not_persistent period'
execute s:option . '\%(' . join(split(s:options . ' ' . s:tessent), '\|') . '\)' . s:optionEnd
unlet s:options s:tessent

" Let the backtracking engine skip to a literal dash before testing the gap.
let s:dash = '/\%#=1-\%([^[:space:]]-\)\@2<!'
" Only a bracketed script can end a computed time with ]. Pass this
" context along the value after Tcl finishes each substitution.
let s:timeWord = ' contained transparent start=/\%#=2' . s:timeStart . '/'
      \ . ' excludenl end=/\%#=1\ze\%([^0-9.eE+$[(-]\|$\|' . s:duration . '\)/'
      \ . ' contains=tclNumber,tclVarRef,tclEmbeddedStatement,pdlPeriodKey nextgroup='
for [s:p, s:end] in [['pdl', s:wordEnd], ['pdlOuter', s:bareEnd]]
  execute 'syntax match pdlClockSwitch contained transparent excludenl containedin=' . s:p . 'ClockArgs '
        \ . s:dash . 'period' . s:end . '/ contains=pdlOption nextgroup=' . s:p . 'Period'
  execute 'syntax match ' . s:p . 'Period contained transparent /\%#=2' . s:gap
        \ . '/ contains=tclLineContinue nextgroup=' . s:p . 'PeriodWord'
  execute 'syntax match ' . s:p . 'Period contained transparent excludenl /\%#=2' . s:gap
        \ . '\%("\|\%(' . s:time . '\|{' . s:time . '}\|' . s:variable . '\)' . s:end . '\)'
        \ . '/ contains=tclNumber,tclVarRef,tclString,tclLineContinue nextgroup=' . s:p . 'PeriodGap'
  execute 'syntax region ' . s:p . 'PeriodWord' . s:timeWord . s:p . 'TimeUnit,' . s:p . 'PeriodGap'
  execute 'syntax region ' . s:p . 'DurationWord' . s:timeWord . s:p . 'TimeUnit'
  execute 'syntax match ' . s:p . 'PeriodGap contained transparent /\%#=2' . s:gap
        \ . '/ contains=tclLineContinue nextgroup=' . s:p . 'TimeUnit'
endfor
unlet s:p s:end s:timeWord s:timeStart
" A nested command can exceed the flat array key pattern. Keep spaces
" and punctuation in the key until its closing parenthesis.
syntax region pdlPeriodKey contained transparent start=/(/ excludenl end=/)\|$/
      \ contains=@pdlSubstitution,pdlMessageEscape,pdlPeriodKey,tclLineContinue
execute 'syntax match pdlTimeUnit contained excludenl /' . s:unit . s:wordEnd . '/'
execute 'syntax match pdlOuterTimeUnit contained transparent excludenl /' . s:unit . s:bareEnd . '/ contains=pdlTimeUnit'
unlet s:time s:unit s:duration s:variable

" Keep values local to the switch. Only the inner form can end at ].
execute s:option . '\%(capture\|update\|broadcast\)' . s:optionEnd . ' nextgroup=@pdlBooleanArg skipwhite'
syntax cluster pdlBooleanArg contains=tclBoolean,tclString,pdlBooleanContinue
syntax cluster pdlModeArg contains=pdlWriteMode,tclBoolean,tclString,pdlModeContinue
syntax cluster pdlOuterModeArg contains=pdlOuterWriteMode,tclBoolean,tclString,pdlOuterModeContinue
execute 'syntax match pdlWriteMode contained excludenl /auto' . s:wordEnd . '/'
execute 'syntax match pdlOuterWriteMode contained transparent excludenl /auto' . s:bareEnd . '/ contains=pdlWriteMode'

" Tessent iForcePort and iComparePort accept a state pair or a Tcl list.
syntax cluster pdlAfterArg contains=pdlTransition,pdlPairs,tclString,pdlAfterContinue
syntax cluster pdlOuterAfterArg contains=pdlOuterTransition,pdlOuterPairs,tclString,pdlOuterAfterContinue
let s:state = '\%(RESET\|IDLE\|[DI]R\%(SELECT\|CAPTURE\|SHIFT\|EXIT[12]\|PAUSE\|UPDATE\)\)'
let s:pair = s:state . ':' . s:state
let s:pairs = '{' . s:space . s:pair . '\%(' . s:listSpace . '\+' . s:pair . '\)*' . s:space . '}'
execute 'syntax match pdlTransition contained excludenl /\%#=1' . s:pair . s:wordEnd . '/'
execute 'syntax match pdlOuterTransition contained transparent excludenl /\%#=1' . s:pair . s:bareEnd . '/ contains=pdlTransition'
for [s:p, s:end] in [['pdl', s:wordEnd], ['pdlOuter', s:bareEnd]]
  execute 'syntax match pdlWriteSwitch contained transparent excludenl containedin=' . s:p . 'WriteArgs '
        \ . s:dash . 'ignore_when_value_already_present' . s:end . '/ contains=pdlOption nextgroup=@' . s:p . 'ModeArg skipwhite'
  execute 'syntax match pdlPortSwitch contained transparent excludenl containedin=' . s:p . 'PortArgs '
        \ . s:dash . 'after' . s:end . '/ contains=pdlOption nextgroup=@' . s:p . 'AfterArg skipwhite'
  execute 'syntax match ' . s:p . 'Pairs contained transparent excludenl /\%#=2' . s:pairs . s:end
        \ . '/ contains=tclLineContinue,pdlTransition'
endfor
" IEEE 7.6(k), 7.9.8. A switch spelling in iCall is a procedure argument.
" Keep known option colors, but leave scope switches to get_icl_scope and
" keep the Tessent port and write values literal outside those commands.
for [s:p, s:end] in items(s:callEnd)
  execute 'syntax match pdlCallSwitch contained transparent excludenl containedin=' . s:p . 'CallArgs '
        \ . s:dash . '\%(' . s:scopeOption . '\>\)\@!'
        \ . '\%(after\s\+' . s:pair . '\|ignore_when_value_already_present\s\+auto\|\a\w*\)' . s:end
        \ . '/ contains=pdlOption nextgroup=pdlCallNames,pdlCallContinue,@pdlOperand skipwhite'
endfor
" Scan plain arguments in batches so Vim need not find the end of the
" enclosing call after every name. Bound repetition for 'maxmempattern'.
syntax match pdlCallNames contained transparent /\%#=1\<[A-Za-z]\w*\%(\s\+[A-Za-z]\w*\)\{2,127}\ze\%([;[:space:]]\|$\)/
      \ contains=pdlName nextgroup=pdlCallNames,pdlCallContinue,@pdlOperand skipwhite
unlet s:callEnd s:scopeOption
unlet s:p s:end s:state s:pair s:pairs s:listSpace s:gap

" Regions take priority over these matches in pdlCommandStart's nextgroup.
" Inside a region the command itself starts the normal operand rules.
let s:cmd = 'syntax match pdlCommand contained excludenl /\%#=1\<i'
execute s:cmd . '\%(Force\|Compare\)Port' . s:wordEnd . '/ containedin=pdlPortArgs nextgroup=@pdlPortArg skipwhite'
execute s:cmd . '\%(Force\|Compare\)Port' . s:wordEnd . '/ containedin=pdlOuterPortArgs nextgroup=@pdlOuterPortArg skipwhite'
execute s:cmd . '\%(Write\|ClockOverride\|Scan\)' . s:wordEnd
      \ . '/ containedin=pdlWriteArgs,pdlOuterWriteArgs,pdlClockArgs,pdlOuterClockArgs nextgroup=@pdlOperand skipwhite'
" A bare ] ends a bracketed command but can be part of a top-level path.
" Check the command position before enabling the Tessent value rules.
for [s:kind, s:cmd] in [['Write', 'iWrite'], ['Port', 'i\%(Force\|Compare\)Port']]
  let s:begin = 'Args contained transparent start=/\%#=1' . s:cmd . '\>'
  " Plain writes need no region. Stop scanning at the first separator,
  " switch, escape, substitution or grouped argument.
  if s:kind ==# 'Write'
    let s:begin .= '\%([^;\\[{"$-]*[-\\[{"$]\)\@='
  endif
  execute 'syntax region pdl' . s:kind . s:begin . s:commandStart . '/' . s:commandEnd . ' contains=TOP'
  execute 'syntax region pdlOuter' . s:kind . s:begin . s:outerStart . '/' . s:outerEnd . ' contains=TOP'
endfor
unlet s:kind s:cmd s:begin
" A closed, nonnumeric field still owns its brace. Across lines only
" follow digit-led vector text, so recovery stops before the next command.
syntax match pdlScanField contained transparent /\%#=1{[^{};\\]*}/ contains=NONE
let s:partial = s:space . '\d\%([0-9a-fA-FxX[:space:]]\|' . s:lineBreak . '\)*'
execute 'syntax match pdlScanField contained transparent excludenl /\%#=2{' . s:partial . '}/ contains=NONE'
execute 'syntax match pdlScanField contained transparent excludenl /\%#=2"' . s:partial
      \ . '\ze\r\=\n\s*i[A-Z]/ contains=NONE'
unlet s:partial
" pdlMessageEscape consumes backslash pairs. A remaining backslash
" escapes the space, so the following brace cannot start a new word.
syntax match pdlScanEscape contained transparent /\\[[:space:]]{/ contains=NONE
" An expanded Tcl list can supply data after -si or -so, or more switches
" after a value. Keep its closing brace inside the scan command.
syntax match pdlScanField contained transparent containedin=pdlScanArgs,pdlOuterScanArgs
      \ /\%#=1{\*}\%([^[:space:]]{\*}\)\@4<!\ze[^]};[:space:]]/ contains=NONE
      \ nextgroup=pdlMessage,tclString,tclEmbeddedStatement
syntax cluster pdlScanData contains=pdlNumber,pdlScanField,tclString,tclEmbeddedStatement,pdlScanContinue
syntax cluster pdlOuterScanData contains=pdlOuterVector,pdlScanField,pdlBareInteger,tclString,tclEmbeddedStatement,pdlOuterScanContinue
for [s:p, s:end, s:stop] in [['pdl', s:wordEnd, s:innerStop], ['pdlOuter', s:bareEnd, s:outerStop]]
  execute 'syntax region ' . s:p . 'ClockArgs contained transparent start=/iClockOverride\>/ end=/\%#=1' . s:stop . ' contains=TOP'
  execute 'syntax match pdlClockSwitch contained transparent excludenl containedin=' . s:p . 'ClockArgs '
        \ . s:dash . 'freq\%(Multiplier\|Divider\)' . s:end . '/ contains=pdlOption nextgroup=pdlVectorGap'
  " Stop the end search at a grouped word. Its contained match extends
  " the region so earlier arguments need not rescan a long vector.
  execute 'syntax region ' . s:p . 'ScanArgs contained transparent start=/iScan\>/'
        \ . ' end=/\%#=1[{"]\%([[:space:]][{"]\)\@2<=\|' . s:stop
        \ . ' contains=pdlCommand,pdlSwitch,pdlMessageEscape,pdlScanEscape,tclString,tclNumber,'
        \ . 'tclVarRef,tclLineContinue,tclEmbeddedStatement'
  execute 'syntax match pdlScanSwitch contained transparent excludenl containedin=' . s:p . 'ScanArgs '
        \ . s:dash . 's[io]' . s:end . '/ contains=pdlOption nextgroup=@' . s:p . 'ScanData skipwhite'
endfor
unlet s:p s:end s:stop s:innerStop s:outerStop s:commandStart s:commandEnd s:outerStart s:outerEnd s:option s:optionEnd s:tag s:dash
" IEEE 7.7 and 7.9.12. Inside scan data allow CR as well as line breaks,
" but leave Tcl's VT and FF separators outside. Tessent also groups decimals.
let s:scanGap = '\%([ \t\r]\|' . s:lineBreak . '\)*'
let s:scan = s:scanGap . '\%(0[bB]' . s:scanGap . '[01xX]\%([01xX \t\r]\|' . s:lineBreak . '\)*'
      \ . '\|0[xX]' . s:scanGap . '[0-9a-fA-FxX]\%([0-9a-fA-FxX \t\r]\|' . s:lineBreak . '\)*'
      \ . '\|\d\%([0-9 \t\r]\|' . s:lineBreak . '\)*\)'
" Keep the NFA for long vectors even with regexpengine=1. The transparent
" outer match checks the word end before handing the text to pdlNumber.
for [s:group, s:end, s:extra] in [['pdlNumber', s:wordEnd, ''],
      \ ['pdlOuterVector transparent', s:bareEnd, ' contains=pdlNumber']]
  let s:vector = 'syntax match ' . s:group . ' contained excludenl /\%#=2'
  execute s:vector . '{' . s:scan . '}' . s:end . '/' . s:extra
  " An unfinished quoted vector must not hide the next command.
  execute s:vector . '"' . s:scan . '\ze\r\=\n\s*i[A-Z]/' . s:extra
  if get(g:, 'icl_pdl_modern_syntax_groups', 0)
    execute s:vector . '"' . s:scan . '"' . s:end . '/' . s:extra
  endif
endfor
unlet s:group s:end s:extra s:vector s:space s:scan s:scanGap s:lineBreak s:wordEnd s:bareEnd
" Scan vectors and literal messages can span arbitrarily many lines.
syntax sync fromstart

highlight default link pdlCommand Statement
highlight default link pdlName Identifier
highlight default link pdlProcedure Function
highlight default link pdlConstant Constant
highlight default link pdlPrefixReset pdlConstant
highlight default link pdlNumber Number
highlight default link pdlPortValue pdlNumber
highlight default link pdlTimeUnit pdlNumber
highlight default link pdlWriteMode pdlConstant
highlight default link pdlTransition pdlConstant
highlight default link pdlOption PreProc
highlight default link pdlLevelOption pdlOption
highlight default link pdlShellOption pdlOption
highlight default link pdlMessage tclString
highlight default link pdlBareMessage pdlMessage
highlight default link pdlQuotedDefault tclString
let b:current_syntax = 'pdl'
let &cpo = s:save_cpo
unlet s:save_cpo
