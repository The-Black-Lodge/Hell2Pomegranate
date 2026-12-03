#!/usr/bin/perl
# Checks project Markdown for the writing style. ./run-tests runs this.
# Modeled on h2macmods/tests/text.t and tests/lib/TextCheck.pm.
use strict;
use warnings;
use utf8;
use Encode ();
use File::Basename qw(dirname);
use lib dirname(__FILE__) . '/lib';
use TextCheck qw(check_markdown check_code);

my $repo = $ENV{REPO} // die "REPO is not set\n";
my $failed = 0;

sub read_utf8 {
	my ($path) = @_;
	open my $fh, '<:raw', $path or die "Cannot read $path: $!\n";
	local $/;
	my $bytes = <$fh>;
	close $fh;
	return Encode::decode('UTF-8', $bytes // '', Encode::FB_CROAK());
}

# ---- Unit checks for TextCheck itself ----
{
	my $long = join(' ', ('word') x 26) . '.';
	my $step = '1. ' . join(' ', ('word') x 21) . '.';
	my @em = check_markdown("One \x{2014} two.");
	if (!@em || $em[0] !~ /long dash/) {
		print "TextCheck missed an em dash\n";
		$failed = 1;
	}
	my @con = check_markdown("Good.\n\nDo not. You can't.");
	if (!grep { /contraction: can't/ } @con) {
		print "TextCheck missed a contraction\n";
		$failed = 1;
	}
	my @ls = check_markdown($long);
	if (!grep { /long sentence \(26 words/ } @ls) {
		print "TextCheck missed a long sentence\n";
		$failed = 1;
	}
	my @st = check_markdown($step);
	if (!grep { /long sentence \(21 words/ } @st) {
		print "TextCheck missed a long step\n";
		$failed = 1;
	}
	my $link_dir = ($ENV{H2_TEST_RUN} // '.') . '/text-check';
	mkdir $link_dir unless -d $link_dir;
	open my $tf, '>', "$link_dir/there.md" or die $!;
	close $tf;
	my @broken = check_markdown('See [this](missing.md).', folder => $link_dir);
	if (!grep { /broken link/ } @broken) {
		print "TextCheck missed a broken link\n";
		$failed = 1;
	}
	my @ok = check_markdown("Run `don't \x{2014} stop`. The mod's name.");
	if (@ok) {
		print "TextCheck flagged protected code text\n";
		$failed = 1;
	}
}

# ---- Project Markdown ----
my %warnings = (
	'SECURITY.md' => ['Warning: do not put a security problem in a public issue or on Discord.'],
	'README.md'   => ['**Work in progress.**'],
	'docs/details.md' => [
		'Warning: make a backup of your saves before you install or remove mods.',
		'Do not share a build from scripts/make-release.sh or scripts/build-clean.sh until you test it in the game.',
	],
	'thunderstore/README.md' => [
		'**This package is for macOS only.**',
		'Warning: make a backup of your saves before you install or remove mods.',
	],
);
my %allowed = (
	'docs/writing-style.md' => [q{not "don't"}],
);

my @paths = (
	'README.md',
	'SECURITY.md',
	'CLAUDE.md',
	'CONTEXT.md',
	'docs/writing-style.md',
	'docs/details.md',
	'docs/mod-state.md',
	'docs/rom-memory-support.md',
	'docs/tested-versions.md',
	'thunderstore/README.md',
	'thunderstore/CHANGELOG.md',
	glob("$repo/docs/agents/*.md"),
	glob("$repo/docs/adr/*.md"),
);
for my $full (@paths) {
	my $path = $full;
	$path =~ s{^\Q$repo\E/}{};
	my $text = read_utf8("$repo/$path");
	my ($folder) = "$repo/$path" =~ m{^(.*)/};
	my @problems = check_markdown(
		$text,
		folder   => $folder,
		root     => $repo,
		warnings => $warnings{$path},
		allowed  => $allowed{$path},
	);
	for my $p (@problems) {
		print "$path:$p\n";
		$failed = 1;
	}
}

# ---- CLAUDE.md must point at the writing style ----
{
	my $claude = read_utf8("$repo/CLAUDE.md");
	if ($claude !~ /docs\/writing-style\.md/) {
		print "CLAUDE.md: missing link to docs/writing-style.md\n";
		$failed = 1;
	}
}

exit $failed;
