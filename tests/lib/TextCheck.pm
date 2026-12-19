package TextCheck;

# Finds text that doesn't follow the writing style (h2-workspace notes/hell2pomegranate/writing-style.md). It only reports problems and never changes a file.
# A person still needs to read the text: this can't find every kind of mistake.
use strict;
use warnings;
use File::Basename ();

our @EXPORT_OK = qw(check_markdown check_code);
use Exporter 'import';

my $MAX_WORDS       = 25;
my $MAX_STEP_WORDS  = 20;    # for numbered steps
my $CONTRACTION = qr/\b(?:\w+n['\x{2019}]t|\w+['\x{2019}](?:re|ll|ve|m|d)|(?:it|that|there|here|what|who|let|he|she)['\x{2019}]s)\b/i;

# Checks one Markdown file. Returns a list of problems, each starting with its line number.
#   folder   => the folder that the file's links and commands start from
#   root     => the top folder of the repository, where commands run
#   warnings => warnings that the file must include
#   allowed  => exact text to skip, for text that must not change
sub check_markdown {
    my ($text, %options) = @_;
    my (@problems, $fence, $fence_type);
    my $number = 0;
    for my $line (split /\n/, $text, -1) {
        $number++;
        if ($line =~ /^\s*(```+|~~~+)\s*(\w*)/) {
            if    (!defined $fence)                { ($fence, $fence_type) = ($1, $2) }
            elsif (index($1, $fence) == 0 && !$2) { $fence = undef }
            next;
        }
        if (defined $fence) {
            push @problems, map { "$number: $_" } check_command($line, $options{root})
                if $fence_type =~ /^(?:sh|bash|zsh)$/ && defined $options{root};
            next;
        }
        push @problems, map { "$number: $_" } check_links($line, $options{folder}) if defined $options{folder};
        push @problems, map { "$number: $_" } check_line($line, @{ $options{allowed} || [] });
    }
    push @problems, "$number: a code block has no end" if defined $fence;

    (my $joined = $text) =~ s/\s+/ /g;
    for my $warning (@{ $options{warnings} || [] }) {
        push @problems, "1: missing warning: $warning" if index($joined, $warning) < 0;
    }
    return @problems;
}

# Checks the text in a Perl script's strings. Comments aren't app text.
sub check_code {
    my ($code) = @_;
    my @problems;
    my $number = 0;
    for my $line (split /\n/, $code, -1) {
        $number++;
        last if $line eq '__END__';
        next if $line =~ /^\s*#/;
        while ($line =~ /"((?:[^"\\]|\\.)*)"|'((?:[^'\\]|\\.)*)'/g) {
            my $string = defined $1 ? $1 : $2;
            next if $string !~ /[A-Za-z] [A-Za-z]/ && $string !~ $CONTRACTION;
            $string =~ s/\\n/ /g;
            $string =~ s/\\(.)/$1/g;
            push @problems, map { "$number: $_" } check_words($string);
        }
    }
    return @problems;
}

sub check_line {
    my ($line, @allowed) = @_;
    for my $text (@allowed) {
        my $at = index $line, $text;
        substr($line, $at, length $text) = 'TEXT' if $at >= 0;
    }
    $line =~ s/(`+).*?\1/CODE/g;                         # commands and code
    $line =~ s/!?\[([^\]]*)\]\([^)]*\)/$1/g;             # keep only the text of a link
    $line =~ s{<?https?://\S+}{LINK}g;
    my $is_step = $line =~ /^\s*\d+\.\s/;
    $line =~ s/^\s*(?:[-*+]|\d+\.|>|#+)\s+//;
    $line =~ s/\*\*|__//g;
    # Each cell in a table is separate text.
    my @parts = $line =~ /^\s*\|/ ? split(/\|/, $line) : ($line);
    return map { check_words($_, $is_step ? $MAX_STEP_WORDS : $MAX_WORDS) } @parts;
}

sub check_words {
    my ($text, $max) = @_;
    $max ||= $MAX_WORDS;
    my @problems;
    push @problems, 'a long dash: use a period, a comma or a colon' if $text =~ /[\x{2013}\x{2014}]|\w -- \w/;
    push @problems, "a contraction: $1" if $text =~ /($CONTRACTION)/;
    for my $sentence (split /(?<=[.!?:])["')]*\s+/, $text) {
        my $words = () = $sentence =~ /[\w\x{2019}'.\/-]*\w[\w\x{2019}'.\/-]*/g;
        push @problems, "a long sentence ($words words, not $max): " . substr($sentence, 0, 60) if $words > $max;
    }
    return @problems;
}

sub check_links {
    my ($line, $folder) = @_;
    $line =~ s/(`+).*?\1//g;
    my @problems;
    while ($line =~ /\]\(([^)\s]+)\)/g) {
        my $target = $1;
        next if $target =~ /^(?:[a-z][a-z0-9+.-]*:|#)/i;
        $target =~ s/#.*//;
        push @problems, "a broken link: $target" unless -e "$folder/$target";
    }
    return @problems;
}

# Commands that run something in the repository need it to exist.
sub check_command {
    my ($line, $root) = @_;
    $line =~ s/^\s*(?:\w+=\S*\s+)*//;
    return unless $line =~ m{^\./(\S+)};
    return -f "$root/$1" && -x _ ? () : "a command that does not exist: ./$1";
}

1;
